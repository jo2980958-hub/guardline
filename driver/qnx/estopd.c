/*
 * estopd: the stop-line driver, a QNX resource manager at /dev/estop.
 *
 *   cat /dev/estop                     state, first-out cause, lines, history
 *   echo reset > /dev/estop            deliberate reset (ability guardline/reset)
 *   echo ack   > /dev/estop            acknowledge a fault (guardline/reset)
 *   echo stop  > /dev/estop            operator stop (anyone with write access)
 *   devctl(DCMD_ESTOP_CLAIM/PERMIT)    the vision heartbeat (guardline/vision)
 *   devctl(DCMD_ESTOP_STATUS)          the same status as a struct
 *
 * Threads and priorities (SCHED_FIFO):
 *   estop-sentinel -S (default 70) independent stall watchdog: wakes every
 *                                  tick on an absolute CLOCK_MONOTONIC sleep
 *                                  and runs the deadline check itself, so a
 *                                  starved dispatch thread cannot hold power
 *   estop-inputs  -i (default 66)  e-stop / door / reset / feedback edges
 *   main          -p (default 55)  resmgr dispatch: client messages, plus
 *                                  two timer pulses at -P priority (65):
 *                                  the heartbeat deadline (one-shot,
 *                                  absolute) and the watchdog tick
 * The stop path (sentinel, inputs, pulses) sits above 63, the most an
 * unprivileged process may ask for, so a uid-1000 SCHED_FIFO 63 busy loop
 * cannot starve it (measured on QEMU: before this, such a loop on every
 * vCPU delayed the stop by up to 4 s). Priorities above 63 need the
 * priority ability, which root has and the security policy grants.
 *
 * Fail-safe chain: power is permitted only in RUN; every stop writes the
 * coil lines before replying to anyone; the coils are held by a hardware
 * monostable that needs the watchdog line toggled every tick, so if this
 * process dies, hangs or is starved, the relays release on their own.
 * When the vision client's descriptor closes (including when the kernel
 * closes it because the process died), io_close_ocb stops the machine at
 * once instead of waiting for the heartbeat deadline.
 *
 * Copyright 2026 guardline authors. MIT licence.
 */
#include <errno.h>
#include <pthread.h>
#include <fcntl.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "estopd_priv.h"
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <sys/procmgr.h>
#include <sys/slog2.h>
#include <sys/trace.h>

#include "gl_driver.h"
#include "gl_pins.h"
#include "gl_text.h"
#include "hw_rpigpio.h"
#include "inputs.h"
#include "estopd_setup.h"
#include <secpol/secpol.h>
#include <stdbool.h>

gl_drv_t drv;
static rpigpio_t gpio;
static gl_inputs_t inputs;
static iofunc_attr_t dev_attr;
static iofunc_mount_t dev_mount;
struct estop_ocb *owner; /* the OCB that holds the vision channel */
uint32_t owner_pid;
static timer_t deadline_timer, tick_timer;
int able_vision, able_reset;
static int verbose;
slog2_buffer_t slog;

/* ---- trace + log -------------------------------------------------------- */

static void trace_hook(int ev, uint32_t a, uint32_t b)
{
    /* user events 1..5 line up with GL_TR_*; tracelogger + System Profiler
     * turn them into the latency timeline */
    TraceEvent(_NTO_TRACE_INSERTSUSEREVENT, _NTO_TRACE_USERFIRST + ev, (int)a, (int)b);
    if (ev == GL_TR_STATE && slog)
        slog2f(slog, 0, SLOG2_INFO, "estopd: %s %s", gl_state_name(a), gl_cause_name(b));
}

/* ---- deadline timer ------------------------------------------------------ */

void rearm(void)
{
    /* called from the dispatch thread and the input thread: read the next
     * deadline and arm the timer as one step, so a stale value computed by
     * one thread cannot overwrite a fresher one from the other */
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&lock);
    struct itimerspec its;
    memset(&its, 0, sizeof its);
    uint64_t t = gld_next_deadline(&drv);
    if (t != GL_NEVER) {
        if (t == 0)
            t = 1;
        its.it_value.tv_sec = (time_t)(t / 1000000000ull);
        its.it_value.tv_nsec = (long)(t % 1000000000ull);
    }
    /* absolute CLOCK_MONOTONIC; an expiry already in the past fires at once */
    timer_settime(deadline_timer, TIMER_ABSTIME, &its, NULL);
    pthread_mutex_unlock(&lock);
}

static int on_deadline(message_context_t *ctp, int code, unsigned flags, void *h)
{
    (void)ctp; (void)code; (void)flags; (void)h;
    gld_timer(&drv);
    rearm();
    return 0;
}

/* The stall watchdog. It does not kick the relay watchdog (that stays on the
 * dispatch thread, so a stuck dispatch loop still lets the monostable drop
 * the relays); it only enforces the heartbeat deadline. gld_timer() takes
 * the driver lock, which is PTHREAD_PRIO_INHERIT, so if a lower-priority
 * thread holds it while preempted, the holder runs at this priority until
 * it lets go. */
static unsigned sentinel_tick_ms = 10;
static void *sentinel(void *arg)
{
    (void)arg;
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    for (;;) {
        next.tv_nsec += (long)sentinel_tick_ms * 1000000L;
        while (next.tv_nsec >= 1000000000L) {
            next.tv_nsec -= 1000000000L;
            next.tv_sec++;
        }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
        uint64_t t = gld_next_deadline(&drv);
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        uint64_t n = (uint64_t)now.tv_sec * 1000000000ull + (uint64_t)now.tv_nsec;
        if (t != GL_NEVER && t <= n) {
            gld_timer(&drv);
            rearm();
        }
    }
    return NULL;
}

static int sentinel_start(int prio)
{
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
    struct sched_param sp = {.sched_priority = prio};
    pthread_attr_setschedparam(&attr, &sp);
    pthread_t tid;
    int err = pthread_create(&tid, &attr, sentinel, NULL);
    pthread_attr_destroy(&attr);
    if (err == EOK)
        pthread_setname_np(tid, "estop-sentinel");
    return err;
}

static int on_tick(message_context_t *ctp, int code, unsigned flags, void *h)
{
    (void)ctp; (void)code; (void)flags; (void)h;
    gld_kick(&drv);
    rearm();
    return 0;
}

/* ---- OCB allocation (extended OCB holds the read snapshot) --------------- */

static struct estop_ocb *ocb_calloc(resmgr_context_t *ctp, iofunc_attr_t *attr)
{
    (void)ctp; (void)attr;
    return calloc(1, sizeof(struct estop_ocb));
}

static void ocb_free(struct estop_ocb *ocb)
{
    free(ocb);
}

static iofunc_funcs_t ocb_funcs = {_IOFUNC_NFUNCS, ocb_calloc, ocb_free, NULL, NULL, NULL};

/* ---- I/O handlers ----------------------------------------------------------- */

static int io_close_ocb(resmgr_context_t *ctp, void *reserved, RESMGR_OCB_T *ocb)
{
    if (ocb == owner) {
        /* the vision process closed its descriptor or died: stop now */
        owner = NULL;
#ifndef GL_ABLATE_STOP_SIDE
        gld_release(&drv, owner_pid);
#else
        /* tools/build-ablation.sh only, never installed: the comparison build
         * in which a dead vision process is not a stop (a "stop-side" camera) */
        drv.core.claimed = 0;
        drv.core.owner_pid = 0;
#endif
        owner_pid = 0;
        rearm();
        if (slog)
            slog2c(slog, 0, SLOG2_WARNING, "estopd: vision channel closed");
    }
    return iofunc_close_ocb_default(ctp, reserved, &ocb->hdr);
}

/* Abilities outlive the process that created them. A restarted estopd (SLM
 * restarts it after a crash) gets the same id back when it asks with the same
 * domain flags; with different flags procmgr_ability_create() fails with
 * EEXIST (seen on QNX 8.0), and the first creator's domain stays in force. */
static int estopd_ability(const char *name, unsigned adn)
{
    int id = procmgr_ability_create(name, adn);
    if (id == -EEXIST) {
        id = procmgr_ability_lookup(name);
        fprintf(stderr, "estopd: ability %s already exists with other domain flags; "
                        "using it as it is (reboot to change -o)\n", name);
        if (slog)
            slog2f(slog, 0, SLOG2_WARNING, "estopd: ability %s exists with other flags", name);
    }
    return id;
}

/* ---- main ------------------------------------------------------------------------ */

int main(int argc, char **argv)
{
    const char *dev = GL_DEVICE_PATH, *gpio_path = "/dev/gpio/msg", *user = NULL;
    gl_config_t cfg;
    gl_config_defaults(&cfg);
    gl_pins_t pins;
    gl_pins_defaults(&pins);
    int prio = 55, pulse_prio = 65, in_prio = 66, sentinel_prio = 70, irq = -1, open_ables = 0;
    unsigned tick_ms = 10;
    int opt;

    char *end;
    while ((opt = getopt(argc, argv, "d:g:m:t:a:c:r:k:L:DFp:P:i:S:I:u:ovh")) != -1) {
        switch (opt) {
        case 'd': dev = optarg; break;
        case 'g': gpio_path = optarg; break;
        case 'm':
            if (gl_pins_parse(&pins, optarg)) {
                fprintf(stderr, "estopd: bad pin map '%s'\n", optarg);
                return EXIT_FAILURE;
            }
            break;
        case 't': cfg.hb_timeout_ms = (uint32_t)atoi(optarg); break;
        case 'a': cfg.max_frame_age_ms = (uint32_t)atoi(optarg); break;
        case 'c': cfg.vision_stop_cat = (uint32_t)atoi(optarg); break;
        case 'r': cfg.cat1_ms = (uint32_t)atoi(optarg); break;
        case 'k': tick_ms = (unsigned)atoi(optarg); break;
        case 'L': /* vision restart cap: n[:window_ms], 0 = off */
            cfg.vision_loss_cap = (uint32_t)strtoul(optarg, &end, 10);
            if (*end == ':')
                cfg.vision_loss_window_ms = (uint32_t)strtoul(end + 1, NULL, 10);
            break;
        case 'D': cfg.use_door = 0; pins.door = -1; break;
        case 'F': cfg.use_feedback = 0; pins.fb = -1; break;
        case 'p': prio = atoi(optarg); break;
        case 'P': pulse_prio = atoi(optarg); break;
        case 'i': in_prio = atoi(optarg); break;
        case 'S': sentinel_prio = atoi(optarg); break;
        case 'I': irq = atoi(optarg); break;
        case 'u': user = optarg; break;
        case 'o': open_ables = 1; break;
        case 'v': verbose++; break;
        default: estopd_usage(); return EXIT_FAILURE;
        }
    }
    setvbuf(stdout, NULL, _IOLBF, 0); /* logs under SLM or a redirect */
    const char *bad = gl_config_check(&cfg);
    if (bad || tick_ms < 1 || tick_ms > 100) {
        fprintf(stderr, "estopd: %s\n", bad ? bad : "tick must be 1..100 ms");
        return EXIT_FAILURE;
    }

    slog2_buffer_set_config_t sc;
    memset(&sc, 0, sizeof sc);
    sc.buffer_set_name = "estopd";
    sc.num_buffers = 1;
    sc.verbosity_level = SLOG2_INFO;
    sc.buffer_config[0].buffer_name = "estopd";
    sc.buffer_config[0].num_pages = 4;
    if (slog2_register(&sc, &slog, 0) == -1)
        slog = 0;

    /* the dispatch thread runs at a fixed real-time priority */
    struct sched_param sp = {.sched_priority = prio};
    if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) != EOK)
        fprintf(stderr, "estopd: cannot set SCHED_FIFO %d\n", prio);

    /* 1. hardware first, in the safe state: coils LOW before anything else */
    int err = rpigpio_open(&gpio, gpio_path, &pins);
    if (err) {
        fprintf(stderr, "estopd: %s: %s\n", gpio_path, strerror(err));
        return EXIT_FAILURE;
    }
    if (gld_init(&drv, &cfg, &rpigpio_ops, &gpio, trace_hook) != 0) {
        fprintf(stderr, "estopd: cannot drive the safe state\n");
        return EXIT_FAILURE;
    }

    /* 2. abilities checked per request: the vision channel and reset are
     * privileges a security policy grants to named process types */
    unsigned adn = PROCMGR_ADN_ROOT | (open_ables ? PROCMGR_ADN_NONROOT : 0);
    able_vision = estopd_ability("guardline/vision", adn);
    able_reset = estopd_ability("guardline/reset", adn);
    if (able_vision < 0 || able_reset < 0) {
        fprintf(stderr, "estopd: procmgr_ability_create: %s\n",
                strerror(-(able_vision < 0 ? able_vision : able_reset)));
        return EXIT_FAILURE;
    }

    /* 3. the resource manager */
    dispatch_t *dpp = dispatch_create_channel(-1, DISPATCH_FLAG_NOLOCK);
    if (!dpp) {
        perror("estopd: dispatch_create_channel");
        return EXIT_FAILURE;
    }
    resmgr_attr_t rattr;
    memset(&rattr, 0, sizeof rattr);
    rattr.nparts_max = 1;
    rattr.msg_max_size = 2048;

    static resmgr_connect_funcs_t cfuncs;
    static resmgr_io_funcs_t iofuncs;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &cfuncs, _RESMGR_IO_NFUNCS, &iofuncs);
    iofuncs.read = estopd_io_read;
    iofuncs.write = estopd_io_write;
    iofuncs.devctl = estopd_io_devctl;
    iofuncs.close_ocb = io_close_ocb;

    iofunc_attr_init(&dev_attr, S_IFCHR | 0660, NULL, NULL);
    iofunc_mount_init(&dev_mount, sizeof dev_mount);
    dev_mount.funcs = &ocb_funcs;
    dev_attr.mount = &dev_mount;

    /* like resmgr_attach(), but a policy's mount_point rule can set the
     * owner and mode of /dev/estop (root:1050 rw-rw---- in guardline.secpol) */
    bool perms_from_policy = false;
    if (secpol_resmgr_attach(NULL, dpp, &rattr, dev, _FTYPE_ANY, 0, &cfuncs, &iofuncs, &dev_attr,
                             &perms_from_policy) == -1) {
        perror("estopd: secpol_resmgr_attach");
        return EXIT_FAILURE;
    }

    /* 4. timers deliver pulses into the same dispatch loop */
    int coid = message_connect(dpp, MSG_FLAG_SIDE_CHANNEL);
    if (coid == -1 ||
        estopd_make_timer(dpp, coid, pulse_prio, &deadline_timer, on_deadline) ||
        estopd_make_timer(dpp, coid, pulse_prio, &tick_timer, on_tick)) {
        perror("estopd: timers");
        return EXIT_FAILURE;
    }
    struct itimerspec tick = {{0, (long)tick_ms * 1000000L}, {0, (long)tick_ms * 1000000L}};
    timer_settime(tick_timer, 0, &tick, NULL);

    /* 5. input edges: the input thread, fed by the GPIO server (or an IST) */
    inputs.drv = &drv;
    inputs.after = rearm;
    inputs.prio = in_prio;
    inputs.irq = irq;
    if ((err = gl_inputs_start(&inputs)) != 0 ||
        (irq < 0 && (err = rpigpio_watch(&gpio, inputs.coid, in_prio, GL_PULSE_GPIO)) != 0)) {
        fprintf(stderr, "estopd: input events: %s\n", strerror(err));
        return EXIT_FAILURE;
    }
    gld_inputs_changed(&drv); /* sample once now that edges are armed */
    rearm();
    sentinel_tick_ms = tick_ms;
    if ((err = sentinel_start(sentinel_prio)) != EOK) {
        fprintf(stderr, "estopd: sentinel thread at %d: %s\n", sentinel_prio, strerror(err));
        return EXIT_FAILURE;
    }

    /* last step before serving: everything that needed privilege (attach,
     * abilities, interrupt, priorities) is done */
    const char *how = "";
    if (estopd_drop_privileges(user, &how) != 0) {
        perror("estopd: dropping privileges");
        return EXIT_FAILURE;
    }
    if (!perms_from_policy) {
        dev_attr.uid = geteuid();
        dev_attr.gid = getegid();
    }
    if (verbose)
        printf("estopd: privileges: %s\n", how);

    if (verbose)
        printf("estopd: %s ready, gpio %s, heartbeat %u ms, tick %u ms, prio main %d pulses %d "
               "inputs %d sentinel %d\n", dev, gpio_path, cfg.hb_timeout_ms, tick_ms, prio,
               pulse_prio, in_prio, sentinel_prio);
    if (slog)
        slog2f(slog, 0, SLOG2_INFO, "estopd: ready on %s, heartbeat %u ms", dev, cfg.hb_timeout_ms);

    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    if (!ctp) {
        perror("estopd: dispatch_context_alloc");
        return EXIT_FAILURE;
    }
    for (;;) {
        ctp = dispatch_block(ctp);
        if (!ctp) {
            perror("estopd: dispatch_block");
            break;
        }
        dispatch_handler(ctp);
    }
    return EXIT_FAILURE; /* the monostable drops the relays once ticks stop */
}
