/*
 * guardline safety core: what an operator may ask for (reset, acknowledge,
 * stop), and the rule for when a reset is allowed.
 *
 * Copyright 2026 guardline authors. MIT licence.
 */
#include "gl_core.h"
#include "gl_core_internal.h"

uint32_t gl_reset_blocker(const gl_core_t *c)
{
    if (c->state == GL_STATE_FAULT)
        return c->faults ? c->faults & -c->faults : c->latched;
    if (!c->inputs_valid)
        return GL_CAUSE_HW_ERROR;
    if (c->faults)
        return c->faults & -c->faults;
    if (c->conditions)
        return c->conditions & -c->conditions; /* lowest set bit */
    if (!c->claimed)
        return GL_CAUSE_NO_CHANNEL;
    if (c->hb_expired)
        return GL_CAUSE_HEARTBEAT_LATE;
    if (c->clear_streak < c->cfg.reset_clear_permits)
        return GL_CAUSE_ZONE_OCCUPIED; /* not yet confirmed clear */
    if (c->cfg.use_feedback && !(c->inputs & GL_IN_FB_OPEN))
        return GL_CAUSE_FEEDBACK; /* a relay is still closed: welded? */
    return 0;
}

int gl_reset_ready(const gl_core_t *c)
{
    return c->state == GL_STATE_STOPPED && gl_reset_blocker(c) == 0;
}

int gl_request_reset(gl_core_t *c, uint32_t source, uint64_t now)
{
    (void)source;
    gl_on_timer(c, now);
    if (c->state == GL_STATE_FAULT)
        return GL_ERR_FAULT;
    if (c->state != GL_STATE_STOPPED)
        return GL_ERR_STATE;
    if (!gl_reset_ready(c))
        return GL_ERR_NOT_READY;
    c->latched = 0;
    c->latched_all = 0;
    gli_set_state(c, GL_STATE_RUN, now);
    gli_set_outputs(c, GL_OUT_POWER, now);
    return GL_OK;
}

int gl_ack_fault(gl_core_t *c, uint64_t now)
{
    gl_on_timer(c, now);
    if (c->state != GL_STATE_FAULT)
        return GL_ERR_STATE;
    if (c->faults)
        return GL_ERR_NOT_READY;
    /* still stopped; the operator must now reset as usual */
    gli_set_state(c, GL_STATE_STOPPED, now);
    return GL_OK;
}

int gl_operator_stop(gl_core_t *c, uint64_t now)
{
    if (c->state != GL_STATE_RUN && c->state != GL_STATE_STOPPING)
        return GL_ERR_STATE;
    gli_stop(c, GL_CAUSE_OPERATOR_STOP, 0, now);
    return GL_OK;
}
