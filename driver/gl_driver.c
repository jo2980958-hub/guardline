/*
 * estopd common layer: see gl_driver.h.
 *
 * Copyright 2026 guardline authors. MIT licence.
 */
#include "gl_driver.h"

#include <errno.h>
#include <string.h>
#include <time.h>

uint64_t gl_now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

int gld_errno(int rc)
{
    switch (rc) {
    case GL_OK: return 0;
    case GL_ERR_NOT_READY: return EAGAIN;
    case GL_ERR_FAULT: return EPERM;
    case GL_ERR_STATE: return EALREADY;
    case GL_ERR_BUSY: return EBUSY;
    case GL_ERR_NO_CHANNEL: return ENOTCONN;
    case GL_ERR_REJECTED: return 0; /* reported in the reply */
    default: return EIO;
    }
}

static void trace(gl_drv_t *d, int ev, uint32_t a, uint32_t b)
{
    if (d->trace)
        d->trace(ev, a, b);
}

/* Write the lines the core wants. Called with the lock held, after every
 * core call, before any reply. */
static void apply(gl_drv_t *d)
{
    gl_core_t *c = &d->core;
    for (int attempt = 0; attempt < 2; attempt++) {
        uint32_t want = c->outputs;
        if (d->applied_valid && want == d->applied)
            break;
        int err = d->hw->write_outputs(d->hw_ctx, want);
        if (err == 0) {
            if (d->applied_valid && (d->applied & GL_OUT_POWER) &&
                !(want & GL_OUT_POWER))
                d->power_off_ns = gl_now_ns();
            d->applied = want;
            d->applied_valid = 1;
            trace(d, GL_TR_LINE, want, c->state);
            break;
        }
        /* The write failed: the core faults (outputs off) and we try once
         * more to write the safe state. The dynamic watchdog line stops
         * toggling in FAULT, so the relays drop even if this also fails. */
        d->applied_valid = 0;
        gl_on_hw_error(c, gl_now_ns());
    }
    if (c->state != d->last_state) {
        d->last_state = c->state;
        trace(d, GL_TR_STATE, c->state, c->latched);
    }
}

static void read_inputs_locked(gl_drv_t *d)
{
    uint32_t in = 0;
    int err = d->hw->read_inputs(d->hw_ctx, &in);
    uint64_t now = gl_now_ns();
    if (err) {
        gl_on_hw_error(&d->core, now);
        return;
    }
    if (!d->core.inputs_valid || in != d->core.inputs) {
        trace(d, GL_TR_INPUTS, in, 0);
        gl_on_inputs(&d->core, in, now);
    } else {
        gl_on_timer(&d->core, now);
    }
}

int gld_init(gl_drv_t *d, const gl_config_t *cfg, const gl_hw_ops_t *hw,
             void *hw_ctx, gl_trace_fn tr)
{
    memset(d, 0, sizeof *d);
    pthread_mutexattr_t ma;
    pthread_mutexattr_init(&ma);
#if defined(_POSIX_THREAD_PRIO_INHERIT) && _POSIX_THREAD_PRIO_INHERIT > 0
    /* the input thread runs above the dispatch thread; inherit, don't invert */
    pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_INHERIT);
#endif
    pthread_mutex_init(&d->lock, &ma);
    pthread_mutexattr_destroy(&ma);
    d->hw = hw;
    d->hw_ctx = hw_ctx;
    d->trace = tr;
    uint64_t now = gl_now_ns();
    gl_core_init(&d->core, cfg, now, (uint32_t)(now ^ (now >> 32)) | 1u);
    d->last_state = d->core.state;
    pthread_mutex_lock(&d->lock);
    apply(d); /* drive the safe state before anything else */
    read_inputs_locked(d);
    apply(d);
    int ok = d->applied_valid;
    pthread_mutex_unlock(&d->lock);
    return ok ? 0 : EIO;
}

void gld_inputs_changed(gl_drv_t *d)
{
    pthread_mutex_lock(&d->lock);
    read_inputs_locked(d);
    apply(d);
    pthread_mutex_unlock(&d->lock);
}

void gld_hw_error(gl_drv_t *d)
{
    pthread_mutex_lock(&d->lock);
    gl_on_hw_error(&d->core, gl_now_ns());
    apply(d);
    pthread_mutex_unlock(&d->lock);
}

void gld_timer(gl_drv_t *d)
{
    pthread_mutex_lock(&d->lock);
    trace(d, GL_TR_DEADLINE, d->core.state, 0);
    gl_on_timer(&d->core, gl_now_ns());
    apply(d);
    pthread_mutex_unlock(&d->lock);
}

void gld_kick(gl_drv_t *d)
{
    pthread_mutex_lock(&d->lock);
    /* The periodic tick doubles as an input poll, so a lost edge
     * interrupt costs at most one tick. */
    read_inputs_locked(d);
    apply(d);
    if (d->applied_valid && (d->applied & GL_OUT_POWER) && d->hw->kick)
        if (d->hw->kick(d->hw_ctx) != 0) {
            gl_on_hw_error(&d->core, gl_now_ns());
            apply(d);
        }
    pthread_mutex_unlock(&d->lock);
}

int gld_claim(gl_drv_t *d, uint32_t pid, const char *name, gl_claim_reply_t *r)
{
    pthread_mutex_lock(&d->lock);
    int rc = gl_claim(&d->core, pid, name, gl_now_ns(), r);
    apply(d);
    pthread_mutex_unlock(&d->lock);
    return gld_errno(rc);
}

void gld_release(gl_drv_t *d, uint32_t pid)
{
    pthread_mutex_lock(&d->lock);
    gl_release(&d->core, pid, gl_now_ns());
    apply(d);
    pthread_mutex_unlock(&d->lock);
}

int gld_permit(gl_drv_t *d, const gl_permit_t *p, gl_permit_reply_t *r)
{
    pthread_mutex_lock(&d->lock);
    trace(d, GL_TR_PERMIT, p->seq, p->flags);
    int rc = gl_on_permit(&d->core, p, gl_now_ns(), r);
    apply(d);
    if (r) {
        r->state = d->core.state; /* after any write failure */
    }
    pthread_mutex_unlock(&d->lock);
    return gld_errno(rc);
}

int gld_reset(gl_drv_t *d, uint32_t source)
{
    pthread_mutex_lock(&d->lock);
    read_inputs_locked(d); /* decide on fresh inputs, not cached ones */
    int rc = gl_request_reset(&d->core, source, gl_now_ns());
    apply(d);
    pthread_mutex_unlock(&d->lock);
    return gld_errno(rc);
}

int gld_ack(gl_drv_t *d)
{
    pthread_mutex_lock(&d->lock);
    read_inputs_locked(d);
    int rc = gl_ack_fault(&d->core, gl_now_ns());
    apply(d);
    pthread_mutex_unlock(&d->lock);
    return gld_errno(rc);
}

int gld_stop(gl_drv_t *d)
{
    pthread_mutex_lock(&d->lock);
    int rc = gl_operator_stop(&d->core, gl_now_ns());
    apply(d);
    pthread_mutex_unlock(&d->lock);
    return gld_errno(rc);
}

void gld_status(gl_drv_t *d, gl_status_t *s)
{
    pthread_mutex_lock(&d->lock);
    gl_core_status(&d->core, gl_now_ns(), s);
    pthread_mutex_unlock(&d->lock);
}

uint64_t gld_next_deadline(gl_drv_t *d)
{
    pthread_mutex_lock(&d->lock);
    uint64_t t = gl_next_deadline(&d->core, gl_now_ns());
    pthread_mutex_unlock(&d->lock);
    return t;
}
