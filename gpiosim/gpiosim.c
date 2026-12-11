/*
 * gpiosim: a GPIO resource manager for QEMU targets, where there is no
 * GPIO hardware. It answers the same _IO_MSG protocol as QNX's rpi_gpio
 * (so estopd runs unchanged), and it models the machine's safety wiring:
 *
 *   K1, K2 coils + watchdog monostable -> relays energised or not
 *   relays' auxiliary contacts          -> the feedback input pin
 *
 * Nodes:
 *   /dev/gpio/msg      rpi_gpio message protocol (estopd uses this)
 *   /dev/gpio/<n>      read "0"/"1"; writing "0"/"1" to an INPUT pin sets
 *                      its level, which is how a demo presses the e-stop:
 *                        echo 1 > /dev/gpio/5     # channel A contact opens
 *   /dev/gpio/plant    relay state and the time of the last transition
 *
 * Written from the public message layout only; no rpi_gpio code.
 *
 * Copyright 2026 guardline authors. MIT licence.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* extended OCB: each open keeps its own read snapshot, so a read split
 * across several offsets never mixes two states */
struct sim_ocb;
#define IOFUNC_OCB_T struct sim_ocb
#define RESMGR_OCB_T struct sim_ocb
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <sys/trace.h>

#include "gl_pins.h"
#include "gl_rpigpio_proto.h"

#define NPINS 28
#define NODE_MSG -1
#define NODE_PLANT -2

struct sim_ocb {
    iofunc_ocb_t hdr; /* must be first */
    int len;
    char text[160];
};

struct pin_attr {
    iofunc_attr_t attr; /* must be first */
    int node;           /* pin number, NODE_MSG or NODE_PLANT */
};

typedef struct {
    int used;
    int rcvid;
    void *ocb;
    struct sigevent ev;
    unsigned detect;
} sub_t;

static struct pin_attr nodes[NPINS + 2];
static unsigned level[NPINS], func[NPINS], pud[NPINS];
static sub_t subs[NPINS];
static gl_pins_t pins;
static unsigned hold_ms = 50;
/* the relay watchdog is a hardware monostable on the real machine, so the
 * model of it runs above everything else (72), including guardline's own
 * stop path and any priority an unprivileged process can reach (63) */
static int hold_prio = 72;
static int energised;
static uint64_t last_kick_ns, relay_change_ns;
static unsigned relay_off_reason;
static timer_t hold_timer;
static int verbose;

static uint64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static void notify(int pin)
{
    sub_t *s = &subs[pin];
    if (!s->used)
        return;
    int rising = level[pin] != 0;
    if (!((rising && (s->detect & RPI_EVENT_EDGE_RISING)) ||
          (!rising && (s->detect & RPI_EVENT_EDGE_FALLING))))
        return;
    s->ev.sigev_value.sival_int = rising ? pin : -pin;
    if (MsgDeliverEvent(s->rcvid, &s->ev) == -1)
        s->used = 0; /* client gone */
}

static void set_level(int pin, unsigned v)
{
    v = v ? 1u : 0u;
    if (level[pin] == v)
        return;
    level[pin] = v;
    notify(pin);
}

/* The relay model. Energised only while both coils are driven HIGH and
 * the watchdog has toggled within the hold window. */
static void update_plant(void)
{
    uint64_t now = now_ns();
    int coils = level[pins.k1] && level[pins.k2];
    int wd = last_kick_ns && now - last_kick_ns < (uint64_t)hold_ms * 1000000ull;
    int want = coils && wd;
    if (want == energised)
        return;
    energised = want;
    relay_change_ns = now;
    if (!want)
        relay_off_reason = coils ? 2u : 1u; /* 2 = watchdog ran out */
    TraceEvent(_NTO_TRACE_INSERTSUSEREVENT, _NTO_TRACE_USERFIRST + 20, want, relay_off_reason);
    if (pins.fb >= 0)
        set_level(pins.fb, (unsigned)want); /* NC aux contacts open when energised */
    if (verbose)
        printf("gpiosim: relays %s\n", want ? "energised" : "released");
}

static void arm_hold(void)
{
    struct itimerspec its;
    memset(&its, 0, sizeof its);
    its.it_value.tv_nsec = (long)hold_ms * 1000000L;
    its.it_value.tv_sec = its.it_value.tv_nsec / 1000000000L;
    its.it_value.tv_nsec %= 1000000000L;
    timer_settime(hold_timer, 0, &its, NULL);
}

static int on_hold_expired(message_context_t *ctp, int code, unsigned flags, void *h)
{
    (void)ctp; (void)code; (void)flags; (void)h;
    update_plant();
    return 0;
}

static void output_written(int pin)
{
    if (pin == pins.wdog) {
        last_kick_ns = now_ns();
        arm_hold();
    }
    update_plant();
}

/* ---- /dev/gpio/msg ------------------------------------------------------- */

static int io_msg(resmgr_context_t *ctp, io_msg_t *msg, RESMGR_OCB_T *ocb)
{
    if (((struct pin_attr *)ocb->hdr.attr)->node != NODE_MSG)
        return ENXIO;
    /* like rpi_gpio: reads need the node open for reading, changes for writing */
    int reads = msg->i.subtype == RPI_GPIO_READ || msg->i.subtype == RPI_GPIO_GET_SELECT;
    if (!(ocb->hdr.ioflag & (reads ? _IO_FLAG_RD : _IO_FLAG_WR)))
        return EPERM;
    if (msg->i.mgrid != RPI_GPIO_IOMGR || ctp->offset != 0)
        return EBADMSG;
    size_t need = msg->i.subtype == RPI_GPIO_ADD_EVENT ? sizeof(rpi_gpio_event_t)
                                                       : sizeof(rpi_gpio_msg_t);
    if ((size_t)ctp->size < need)
        return EBADMSG;
    rpi_gpio_msg_t *m = (rpi_gpio_msg_t *)msg;
    if (m->gpio >= NPINS)
        return ERANGE;
    unsigned g = m->gpio;
    switch (m->hdr.subtype) {
    case RPI_GPIO_SET_SELECT: {
        unsigned prev = func[g];
        func[g] = m->value;
        m->value = prev;
        return _RESMGR_PTR(ctp, m, sizeof *m);
    }
    case RPI_GPIO_GET_SELECT:
        m->value = func[g];
        return _RESMGR_PTR(ctp, m, sizeof *m);
    case RPI_GPIO_WRITE:
        if (func[g] != RPI_GPIO_FUNC_OUT)
            return ENXIO;
        set_level((int)g, m->value);
        output_written((int)g);
        return EOK;
    case RPI_GPIO_READ:
        m->value = level[g];
        return _RESMGR_PTR(ctp, m, sizeof *m);
    case RPI_GPIO_PUD:
        pud[g] = m->value;
        return EOK;
    case RPI_GPIO_ADD_EVENT: {
        rpi_gpio_event_t *e = (rpi_gpio_event_t *)msg;
        if (subs[g].used && subs[g].ocb != ocb)
            return EBUSY;
        subs[g] = (sub_t){1, ctp->rcvid, ocb, e->event, e->detect};
        return EOK;
    }
    default:
        return EINVAL;
    }
}

/* ---- /dev/gpio/<n> and /dev/gpio/plant ---------------------------------- */

static int io_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb)
{
    int st = iofunc_read_verify(ctp, msg, &ocb->hdr, NULL);
    if (st != EOK)
        return st;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE)
        return ENOSYS;
    int node = ((struct pin_attr *)ocb->hdr.attr)->node;
    if (ocb->hdr.offset == 0) {
        int n;
        if (node == NODE_PLANT)
            n = snprintf(ocb->text, sizeof ocb->text, "relays %s\nchanged_ns %llu\noff_reason %s\n",
                         energised ? "energised" : "released", (unsigned long long)relay_change_ns,
                         relay_off_reason == 2 ? "watchdog" : relay_off_reason == 1 ? "coil" : "none");
        else if (node >= 0)
            n = snprintf(ocb->text, sizeof ocb->text, "%u\n", level[node]);
        else
            n = 0;
        ocb->len = n < (int)sizeof ocb->text ? n : (int)sizeof ocb->text - 1;
    }
    off_t left = ocb->len - ocb->hdr.offset;
    size_t want = _IO_READ_GET_NBYTES(msg);
    size_t k = left > 0 ? ((size_t)left < want ? (size_t)left : want) : 0;
    _IO_SET_READ_NBYTES(ctp, k);
    if (!k)
        return _RESMGR_NPARTS(0);
    SETIOV(ctp->iov, ocb->text + ocb->hdr.offset, k);
    ocb->hdr.offset += (off_t)k;
    return _RESMGR_NPARTS(1);
}

static int io_write(resmgr_context_t *ctp, io_write_t *msg, RESMGR_OCB_T *ocb)
{
    int st = iofunc_write_verify(ctp, msg, &ocb->hdr, NULL);
    if (st != EOK)
        return st;
    int node = ((struct pin_attr *)ocb->hdr.attr)->node;
    size_t n = _IO_WRITE_GET_NBYTES(msg);
    char c = 0;
    if (node < 0 || n == 0)
        return EINVAL;
    if (resmgr_msgget(ctp, &c, 1, sizeof msg->i) != 1)
        return EIO;
    if (func[node] == RPI_GPIO_FUNC_OUT)
        return EPERM; /* outputs belong to their driver */
    if (c != '0' && c != '1')
        return EINVAL;
    set_level(node, (unsigned)(c - '0'));
    _IO_SET_WRITE_NBYTES(ctp, n);
    return EOK;
}

static int io_close_ocb(resmgr_context_t *ctp, void *reserved, RESMGR_OCB_T *ocb)
{
    for (int i = 0; i < NPINS; i++)
        if (subs[i].used && subs[i].ocb == ocb)
            subs[i].used = 0;
    return iofunc_close_ocb_default(ctp, reserved, &ocb->hdr);
}

static struct sim_ocb *ocb_calloc(resmgr_context_t *ctp, iofunc_attr_t *attr)
{
    (void)ctp; (void)attr;
    return calloc(1, sizeof(struct sim_ocb));
}

static void ocb_free(struct sim_ocb *ocb)
{
    free(ocb);
}

static iofunc_funcs_t ocb_funcs = {_IOFUNC_NFUNCS, ocb_calloc, ocb_free, NULL, NULL, NULL};
static iofunc_mount_t sim_mount;

int main(int argc, char **argv)
{
    const char *mount = "/dev/gpio";
    long msg_gid = -1; /* -g: group of the msg node, for a non-root driver */
    gl_pins_defaults(&pins);
    int opt;
    while ((opt = getopt(argc, argv, "m:w:P:p:g:v")) != -1) {
        switch (opt) {
        case 'm': mount = optarg; break;
        case 'w': hold_ms = (unsigned)atoi(optarg); break;
        case 'P': hold_prio = atoi(optarg); break;
        case 'p':
            if (gl_pins_parse(&pins, optarg)) {
                fprintf(stderr, "gpiosim: bad pin map\n");
                return EXIT_FAILURE;
            }
            break;
        case 'g': msg_gid = strtol(optarg, NULL, 10); break;
        case 'v': verbose++; break;
        default:
            fprintf(stderr, "usage: gpiosim [-m /dev/gpio] [-w hold_ms] [-P hold_pulse_prio] [-p pinspec] [-g msg_gid] [-v]\n");
            return EXIT_FAILURE;
        }
    }
    /* healthy wiring at power-up: safety loops closed (LOW), reset button
     * released (pulled HIGH), relays released (feedback LOW) */
    level[pins.reset] = 1;
    level[pins.estop_b] = gl_estop_b_level(0); /* antivalent channel: HIGH when healthy */

    dispatch_t *dpp = dispatch_create_channel(-1, DISPATCH_FLAG_NOLOCK);
    if (!dpp) {
        perror("gpiosim: dispatch");
        return EXIT_FAILURE;
    }
    iofunc_mount_init(&sim_mount, sizeof sim_mount);
    sim_mount.funcs = &ocb_funcs;
    static resmgr_connect_funcs_t cf;
    static resmgr_io_funcs_t io;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &cf, _RESMGR_IO_NFUNCS, &io);
    io.msg = io_msg;
    io.read = io_read;
    io.write = io_write;
    io.close_ocb = io_close_ocb;
    resmgr_attr_t ra;
    memset(&ra, 0, sizeof ra);
    ra.nparts_max = 1;
    ra.msg_max_size = 512;

    char path[64];
    for (int i = 0; i < NPINS + 2; i++) {
        nodes[i].node = i < NPINS ? i : (i == NPINS ? NODE_MSG : NODE_PLANT);
        iofunc_attr_init(&nodes[i].attr, S_IFCHR | 0660, NULL, NULL);
        nodes[i].attr.mount = &sim_mount;
        /* the msg node is the driver's door; the pin nodes stay root-only */
        if (i == NPINS && msg_gid >= 0)
            nodes[i].attr.gid = (gid_t)msg_gid;
        if (i < NPINS)
            snprintf(path, sizeof path, "%s/%d", mount, i);
        else
            snprintf(path, sizeof path, "%s/%s", mount, i == NPINS ? "msg" : "plant");
        if (resmgr_attach(dpp, &ra, path, _FTYPE_ANY, 0, &cf, &io, &nodes[i].attr) == -1) {
            perror("gpiosim: resmgr_attach");
            return EXIT_FAILURE;
        }
    }

    int code = pulse_attach(dpp, MSG_FLAG_ALLOC_PULSE, 0, on_hold_expired, NULL);
    int coid = message_connect(dpp, MSG_FLAG_SIDE_CHANNEL);
    struct sigevent ev;
    SIGEV_PULSE_INIT(&ev, coid, hold_prio, code, 0);
    if (code == -1 || coid == -1 || timer_create(CLOCK_MONOTONIC, &ev, &hold_timer) == -1) {
        perror("gpiosim: timer");
        return EXIT_FAILURE;
    }

    if (verbose)
        printf("gpiosim: %s ready, watchdog hold %u ms\n", mount, hold_ms);
    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    for (;;) {
        ctp = dispatch_block(ctp);
        if (!ctp)
            break;
        dispatch_handler(ctp);
    }
    return EXIT_FAILURE;
}
