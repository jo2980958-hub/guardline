/* Shared rig for the core tests: simulated time, inputs, relays, vision. */
#ifndef CORE_RIG_H
#define CORE_RIG_H

#include "gl_core.h"
#include "gl_text.h"

#include <string.h>

#define HEALTHY (GL_IN_ESTOP_A_OK | GL_IN_ESTOP_B_OK | GL_IN_DOOR_OK | GL_IN_FB_OPEN)

typedef struct {
    gl_core_t c;
    gl_config_t cfg;
    uint64_t now;
    uint32_t nonce;
    uint32_t seq;
    uint32_t in;
} rig_t;

static inline void rig_init(rig_t *r)
{
    memset(r, 0, sizeof *r);
    gl_config_defaults(&r->cfg);
    r->now = GL_MS(1000);
    gl_core_init(&r->c, &r->cfg, r->now, 42);
}

static inline void rig_init_cfg(rig_t *r, const gl_config_t *cfg)
{
    memset(r, 0, sizeof *r);
    r->cfg = *cfg;
    r->now = GL_MS(1000);
    gl_core_init(&r->c, &r->cfg, r->now, 42);
}

static inline void advance(rig_t *r, uint32_t ms)
{
    r->now += GL_MS(ms);
    gl_on_timer(&r->c, r->now);
}

static inline void inputs(rig_t *r, uint32_t in)
{
    r->in = in;
    gl_on_inputs(&r->c, in, r->now);
}

/* model the relays: feedback follows the power output instantly */
static inline void relays_follow(rig_t *r)
{
    uint32_t in = r->in & ~GL_IN_FB_OPEN;
    if (!(r->c.outputs & GL_OUT_POWER))
        in |= GL_IN_FB_OPEN;
    if (in != r->in)
        inputs(r, in);
}

static inline void claim(rig_t *r)
{
    gl_claim_reply_t rep;
    int rc = gl_claim(&r->c, 100, "zonewatch", r->now, &rep);
    if (rc == GL_OK)
        r->nonce = rep.nonce;
}

static inline int permit_ex(rig_t *r, uint32_t flags, uint32_t frame_age_ms,
                     uint32_t seq, int good_response)
{
    gl_permit_t p = {0};
    gl_permit_reply_t rep;
    p.seq = seq;
    p.response = good_response ? gl_respond(r->nonce, seq) : 0xdeadbeef;
    p.flags = flags;
    p.frame_ns = r->now - GL_MS(frame_age_ms);
    p.decided_ns = r->now;
    int rc = gl_on_permit(&r->c, &p, r->now, &rep);
    r->nonce = rep.nonce;
    return rc;
}

static inline int permit(rig_t *r, uint32_t flags)
{
    return permit_ex(r, flags, 20, ++r->seq, 1);
}

#define CLEAR (GL_PERMIT_ZONE_CLEAR | GL_PERMIT_VIEW_OK)
#define OCCUPIED (GL_PERMIT_VIEW_OK)

/* healthy inputs, vision claimed, three clear frames, reset: RUN */
static inline void bring_up(rig_t *r)
{
    inputs(r, HEALTHY);
    claim(r);
    for (int i = 0; i < 3; i++) {
        advance(r, 80);
        permit(r, CLEAR);
    }
    gl_request_reset(&r->c, GL_SRC_PANEL, r->now);
    relays_follow(r);
}

#endif
