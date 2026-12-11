/*
 * GPIO backend for estopd: a client of /dev/gpio/msg.
 *
 * On a Raspberry Pi 5 the GPIO block sits behind the RP1 south bridge and
 * is owned by QNX's rpi_gpio resource manager; we never map its registers
 * ourselves. Each pin operation is one synchronous MsgSend() of an _IO_MSG
 * to that server. Input edges come back as pulses: rpi_gpio's interrupt
 * service thread (InterruptAttachEvent + InterruptWait) clears the
 * hardware interrupt and delivers our registered event with MsgDeliverEvent.
 *
 * Copyright 2026 guardline authors. MIT licence.
 */
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include <sys/neutrino.h>

#include "gl_rpigpio_proto.h"
#include "hw_rpigpio.h"
#include "guardline/estop.h"

static int gpio_msg(rpigpio_t *h, unsigned subtype, int gpio, unsigned value,
                    unsigned *out)
{
    rpi_gpio_msg_t m;
    memset(&m, 0, sizeof m);
    m.hdr.type = _IO_MSG;
    m.hdr.mgrid = RPI_GPIO_IOMGR;
    m.hdr.subtype = (uint16_t)subtype;
    m.gpio = (unsigned)gpio;
    m.value = value;
    if (out) {
        if (MsgSend(h->fd, &m, sizeof m, &m, sizeof m) == -1)
            return errno;
        *out = m.value;
    } else if (MsgSend(h->fd, &m, sizeof m, NULL, 0) == -1) {
        return errno;
    }
    return 0;
}

static int set_out(rpigpio_t *h, int pin, unsigned level)
{
    return gpio_msg(h, RPI_GPIO_WRITE, pin, level, NULL);
}

static int level_fn(void *ctx, int pin, uint32_t *level)
{
    unsigned v = 0;
    int err = gpio_msg(ctx, RPI_GPIO_READ, pin, 0, &v);
    *level = v ? 1u : 0u;
    return err;
}

static int write_outputs(void *ctx, uint32_t out)
{
    rpigpio_t *h = ctx;
    int err;
    if (!(out & GL_OUT_POWER)) {
        /* stopping: the coils first, nothing may delay them */
        if ((err = set_out(h, h->pins.k1, 0))) return err;
        if ((err = set_out(h, h->pins.k2, 0))) return err;
        return set_out(h, h->pins.stopreq, (out & GL_OUT_STOPREQ) ? 1 : 0);
    }
    if ((err = set_out(h, h->pins.stopreq, (out & GL_OUT_STOPREQ) ? 1 : 0))) return err;
    if ((err = set_out(h, h->pins.k1, 1))) return err;
    return set_out(h, h->pins.k2, 1);
}

static int read_inputs(void *ctx, uint32_t *in)
{
    rpigpio_t *h = ctx;
    return gl_pins_read(&h->pins, level_fn, h, in);
}

static int kick(void *ctx)
{
    rpigpio_t *h = ctx;
    h->wdog_level ^= 1u;
    return set_out(h, h->pins.wdog, h->wdog_level);
}

const gl_hw_ops_t rpigpio_ops = {"rpi_gpio", write_outputs, read_inputs, kick};

int rpigpio_open(rpigpio_t *h, const char *path, const gl_pins_t *pins)
{
    memset(h, 0, sizeof *h);
    h->pins = *pins;
    h->fd = open(path, O_RDWR | O_CLOEXEC);
    if (h->fd == -1)
        return errno;

    int outs[] = {pins->k1, pins->k2, pins->stopreq, pins->wdog};
    int ins[] = {pins->estop_a, pins->estop_b, pins->door, pins->reset, pins->fb};
    int err;
    for (unsigned i = 0; i < sizeof outs / sizeof outs[0]; i++) {
        unsigned prev;
        if ((err = gpio_msg(h, RPI_GPIO_SET_SELECT, outs[i], RPI_GPIO_FUNC_OUT, &prev)))
            return err;
        if ((err = set_out(h, outs[i], 0)))
            return err;
    }
    for (unsigned i = 0; i < sizeof ins / sizeof ins[0]; i++) {
        unsigned prev;
        if (ins[i] < 0)
            continue;
        if ((err = gpio_msg(h, RPI_GPIO_SET_SELECT, ins[i], RPI_GPIO_FUNC_IN, &prev)))
            return err;
        /* a cut wire must read as "open": pull every safety input up */
        if ((err = gpio_msg(h, RPI_GPIO_PUD, ins[i], RPI_GPIO_PUD_UP, NULL)))
            return err;
    }
    return 0;
}

int rpigpio_watch(rpigpio_t *h, int coid, int prio, int code)
{
    SIGEV_PULSE_INIT(&h->ev, coid, prio, code, 0);
    /* rpi_gpio writes +/-gpio into the value, so the event must be updateable */
    SIGEV_MAKE_UPDATEABLE(&h->ev);
    /* only the GPIO server may deliver this event to us */
    if (MsgRegisterEvent(&h->ev, h->fd) == -1)
        return errno;
    int ins[] = {h->pins.estop_a, h->pins.estop_b, h->pins.door, h->pins.reset, h->pins.fb};
    for (unsigned i = 0; i < sizeof ins / sizeof ins[0]; i++) {
        if (ins[i] < 0)
            continue;
        rpi_gpio_event_t m;
        memset(&m, 0, sizeof m);
        m.hdr.type = _IO_MSG;
        m.hdr.mgrid = RPI_GPIO_IOMGR;
        m.hdr.subtype = RPI_GPIO_ADD_EVENT;
        m.gpio = (unsigned)ins[i];
        m.detect = RPI_EVENT_EDGE_RISING | RPI_EVENT_EDGE_FALLING;
        m.event = h->ev;
        m.match = 1;
        if (MsgSend(h->fd, &m, sizeof m, NULL, 0) == -1)
            return errno;
    }
    return 0;
}
