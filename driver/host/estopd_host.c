/*
 * estopd, host adapter. Same driver layer and safety core as the QNX
 * resource manager, with Linux plumbing:
 *
 *   /dev/estop devctl()      ->  SOCK_SEQPACKET socket  <rundir>/estop.sock
 *   timer_create() pulse     ->  timerfd (absolute CLOCK_MONOTONIC)
 *   GPIO edge pulse          ->  datagram on <rundir>/irq.sock
 *   rpi_gpio pins            ->  shared page <rundir>/gpio.bank (sim/)
 *   close of the vision fd   ->  EOF on its socket
 *
 * It exists so the full system can be tested and measured on a Linux
 * machine. It is not the product; driver/qnx/estopd.c is.
 *
 * Copyright 2026 guardline authors. MIT licence.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <getopt.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/timerfd.h>
#include <sys/un.h>
#include <unistd.h>

#include "gl_driver.h"
#include "gl_pins.h"
#include "gl_wire.h"
#include "gl_simgpio.h"

#define MAX_CLIENTS 16

typedef struct {
    gl_simgpio_t *g;
    gl_pins_t pins;
} simhw_t;

static int sim_level(void *ctx, int pin, uint32_t *level)
{
    simhw_t *h = ctx;
    *level = atomic_load(&h->g->level[pin]);
    return 0;
}

static int sim_write(void *ctx, uint32_t out)
{
    simhw_t *h = ctx;
    uint32_t p = (out & GL_OUT_POWER) ? 1 : 0;
    /* power lines first, so a stop never waits on anything else */
    gl_sim_set(h->g, h->pins.k1, p);
    gl_sim_set(h->g, h->pins.k2, p);
    gl_sim_set(h->g, h->pins.stopreq, (out & GL_OUT_STOPREQ) ? 1 : 0);
    return 0;
}

static int sim_read(void *ctx, uint32_t *in)
{
    simhw_t *h = ctx;
    return gl_pins_read(&h->pins, sim_level, h, in);
}

static int sim_kick(void *ctx)
{
    simhw_t *h = ctx;
    uint32_t v = atomic_load(&h->g->level[h->pins.wdog]);
    gl_sim_set(h->g, h->pins.wdog, !v);
    atomic_store(&h->g->kick_ns, gl_sim_now());
    atomic_fetch_add(&h->g->kick_count, 1);
    return 0;
}

static const gl_hw_ops_t sim_ops = {"simgpio", sim_write, sim_read, sim_kick};

static int verbose;
static gl_drv_t drv;

static void trace_print(int ev, uint32_t a, uint32_t b)
{
    if (verbose && ev == GL_TR_STATE)
        fprintf(stderr, "estopd: %s %s\n", gl_state_name(a), gl_cause_name(b));
}

typedef struct {
    int fd;
    uint32_t pid;
    int claimed;
} client_t;

static client_t clients[MAX_CLIENTS];

static void usage(void)
{
    fprintf(stderr,
            "usage: estopd_host [-v] [-t hb_ms] [-a frame_age_ms] [-c 0|1] [-r cat1_ms]\n"
            "                   [-k kick_ms] [-P pinspec] [-D] [-F] [-R rtprio]\n"
            "  -D  no door interlock wired    -F  no relay feedback wired\n"
            "  -R  run SCHED_FIFO at this priority (needs privilege)\n");
}

static void arm_deadline(int tfd)
{
    struct itimerspec its = {0};
    uint64_t t = gld_next_deadline(&drv);
    if (t != GL_NEVER) {
        if (t == 0)
            t = 1;
        its.it_value.tv_sec = (time_t)(t / 1000000000ull);
        its.it_value.tv_nsec = (long)(t % 1000000000ull);
    }
    timerfd_settime(tfd, TFD_TIMER_ABSTIME, &its, NULL);
}

static void handle(client_t *cl, const gl_wire_req_t *rq, ssize_t n, gl_wire_rep_t *rp)
{
    size_t dlen = n > (ssize_t)GL_WIRE_HDR ? (size_t)n - GL_WIRE_HDR : 0;
    memset(rp, 0, GL_WIRE_HDR);
    switch (rq->cmd) {
    case GL_CMD_CLAIM: {
        gl_claim_t c;
        gl_claim_reply_t r;
        if (dlen < sizeof c) { rp->err = EBADMSG; return; }
        memcpy(&c, rq->data, sizeof c);
        c.name[sizeof c.name - 1] = 0;
        if (c.proto_version != GL_PROTO_VERSION) { rp->err = EPROTO; return; }
        if (cl->claimed) { rp->err = EBUSY; return; }
        rp->err = gld_claim(&drv, cl->pid, c.name, &r);
        if (!rp->err) {
            cl->claimed = 1;
            memcpy(rp->data, &r, sizeof r);
            rp->len = sizeof r;
        }
        return;
    }
    case GL_CMD_PERMIT: {
        gl_permit_t p;
        gl_permit_reply_t r;
        if (dlen < sizeof p) { rp->err = EBADMSG; return; }
        if (!cl->claimed) { rp->err = EPERM; return; }
        memcpy(&p, rq->data, sizeof p);
        rp->err = gld_permit(&drv, &p, &r);
        if (!rp->err) {
            memcpy(rp->data, &r, sizeof r);
            rp->len = sizeof r;
        }
        return;
    }
    case GL_CMD_STATUS: {
        gl_status_t s;
        gld_status(&drv, &s);
        memcpy(rp->data, &s, sizeof s);
        rp->len = sizeof s;
        return;
    }
    case GL_CMD_RESET: {
        gl_request_t r = {0};
        if (dlen >= sizeof r) memcpy(&r, rq->data, sizeof r);
        rp->err = gld_reset(&drv, r.source);
        return;
    }
    case GL_CMD_ACKFAULT:
        rp->err = gld_ack(&drv);
        return;
    case GL_CMD_STOP:
        rp->err = gld_stop(&drv);
        return;
    default:
        rp->err = ENOSYS;
    }
}

/* a socket path that does not fit is an error, never silently cut short */
static int set_path(struct sockaddr_un *a, const char *path)
{
    size_t n = strlen(path);
    if (n >= sizeof a->sun_path)
        return -1;
    memcpy(a->sun_path, path, n + 1);
    return 0;
}

static int bind_seqpacket(const char *path)
{
    int s = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    if (set_path(&a, path))
        return -1;
    unlink(path);
    if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 8))
        return -1;
    return s;
}

static int bind_dgram(const char *path)
{
    int s = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    if (set_path(&a, path))
        return -1;
    unlink(path);
    if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof a))
        return -1;
    return s;
}

static volatile sig_atomic_t quit;
static void on_term(int sig) { (void)sig; quit = 1; }

int main(int argc, char **argv)
{
    gl_config_t cfg;
    gl_config_defaults(&cfg);
    simhw_t hw;
    gl_pins_defaults(&hw.pins);
    unsigned kick_ms = 10;
    int rtprio = 0, opt;

    while ((opt = getopt(argc, argv, "vt:a:c:r:k:P:DFR:h")) != -1) {
        switch (opt) {
        case 'v': verbose++; break;
        case 't': cfg.hb_timeout_ms = (uint32_t)atoi(optarg); break;
        case 'a': cfg.max_frame_age_ms = (uint32_t)atoi(optarg); break;
        case 'c': cfg.vision_stop_cat = (uint32_t)atoi(optarg); break;
        case 'r': cfg.cat1_ms = (uint32_t)atoi(optarg); break;
        case 'k': kick_ms = (unsigned)atoi(optarg); break;
        case 'P':
            if (gl_pins_parse(&hw.pins, optarg)) {
                fprintf(stderr, "estopd_host: bad pin spec '%s'\n", optarg);
                return 2;
            }
            break;
        case 'D': cfg.use_door = 0; hw.pins.door = -1; break;
        case 'F': cfg.use_feedback = 0; hw.pins.fb = -1; break;
        case 'R': rtprio = atoi(optarg); break;
        default: usage(); return 2;
        }
    }
    const char *bad = gl_config_check(&cfg);
    if (bad) {
        fprintf(stderr, "estopd_host: %s\n", bad);
        return 2;
    }
    if (kick_ms < 1 || kick_ms > 100) {
        fprintf(stderr, "estopd_host: kick period must be 1..100 ms\n");
        return 2;
    }
    if (rtprio > 0) {
        struct sched_param sp = {.sched_priority = rtprio};
        if (sched_setscheduler(0, SCHED_FIFO, &sp) != 0)
            fprintf(stderr, "estopd_host: SCHED_FIFO %d refused (%s), running normal\n",
                    rtprio, strerror(errno));
    }

    hw.g = gl_sim_map(0);
    if (!hw.g) {
        fprintf(stderr, "estopd_host: no simulated GPIO bank in %s (start plantsim first)\n",
                gl_sim_rundir());
        return 1;
    }
    if (gld_init(&drv, &cfg, &sim_ops, &hw, trace_print) != 0) {
        fprintf(stderr, "estopd_host: could not drive the safe state\n");
        return 1;
    }

    char path[160];
    snprintf(path, sizeof path, "%s/estop.sock", gl_sim_rundir());
    int ls = bind_seqpacket(path);
    snprintf(path, sizeof path, "%s/irq.sock", gl_sim_rundir());
    int irq = bind_dgram(path);
    int tfd = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC | TFD_NONBLOCK);
    int kfd = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC | TFD_NONBLOCK);
    int ep = epoll_create1(EPOLL_CLOEXEC);
    if (ls < 0 || irq < 0 || tfd < 0 || kfd < 0 || ep < 0) {
        perror("estopd_host: setup");
        return 1;
    }
    struct itimerspec kick = {{0, (long)kick_ms * 1000000L}, {0, (long)kick_ms * 1000000L}};
    timerfd_settime(kfd, 0, &kick, NULL);

    struct epoll_event ev = {.events = EPOLLIN};
    ev.data.fd = ls;  epoll_ctl(ep, EPOLL_CTL_ADD, ls, &ev);
    ev.data.fd = irq; epoll_ctl(ep, EPOLL_CTL_ADD, irq, &ev);
    ev.data.fd = tfd; epoll_ctl(ep, EPOLL_CTL_ADD, tfd, &ev);
    ev.data.fd = kfd; epoll_ctl(ep, EPOLL_CTL_ADD, kfd, &ev);
    for (int i = 0; i < MAX_CLIENTS; i++)
        clients[i].fd = -1;

    signal(SIGINT, on_term);
    signal(SIGTERM, on_term);
    signal(SIGPIPE, SIG_IGN);
    if (verbose)
        fprintf(stderr, "estopd_host: ready, %s, heartbeat %u ms\n", gl_sim_rundir(),
                cfg.hb_timeout_ms);
    printf("ready\n");
    fflush(stdout);

    static gl_wire_req_t rq;
    static gl_wire_rep_t rp;
    while (!quit) {
        arm_deadline(tfd);
        struct epoll_event evs[8];
        int n = epoll_wait(ep, evs, 8, -1);
        if (n < 0) {
            if (errno == EINTR) continue;
            perror("epoll_wait");
            break;
        }
        for (int i = 0; i < n; i++) {
            int fd = evs[i].data.fd;
            uint64_t junk;
            if (fd == tfd) {
                if (read(tfd, &junk, sizeof junk) > 0)
                    gld_timer(&drv);
            } else if (fd == kfd) {
                if (read(kfd, &junk, sizeof junk) > 0)
                    gld_kick(&drv);
            } else if (fd == irq) {
                char b[16];
                while (recv(irq, b, sizeof b, 0) > 0)
                    ;
                gld_inputs_changed(&drv);
            } else if (fd == ls) {
                int c = accept4(ls, NULL, NULL, SOCK_CLOEXEC);
                if (c < 0) continue;
                int slot = -1;
                for (int k = 0; k < MAX_CLIENTS; k++)
                    if (clients[k].fd < 0) { slot = k; break; }
                struct ucred cr;
                socklen_t cl = sizeof cr;
                if (slot < 0 || getsockopt(c, SOL_SOCKET, SO_PEERCRED, &cr, &cl)) {
                    close(c);
                    continue;
                }
                clients[slot] = (client_t){c, (uint32_t)cr.pid, 0};
                ev.data.fd = c;
                epoll_ctl(ep, EPOLL_CTL_ADD, c, &ev);
            } else {
                client_t *cl = 0;
                for (int k = 0; k < MAX_CLIENTS; k++)
                    if (clients[k].fd == fd) cl = &clients[k];
                if (!cl) continue;
                ssize_t r = recv(fd, &rq, sizeof rq, 0);
                if (r <= 0) {
                    /* the client is gone; if it owned the vision channel,
                     * that is a stop, now, not at the next deadline */
                    if (cl->claimed)
                        gld_release(&drv, cl->pid);
                    epoll_ctl(ep, EPOLL_CTL_DEL, fd, NULL);
                    close(fd);
                    cl->fd = -1;
                    continue;
                }
                handle(cl, &rq, r, &rp);
                (void)send(fd, &rp, GL_WIRE_HDR + rp.len, MSG_NOSIGNAL);
            }
        }
    }
    /* leaving: drive the safe state; the watchdog line stops toggling too */
    sim_write(&hw, 0);
    return 0;
}
