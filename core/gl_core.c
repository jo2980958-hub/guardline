/*
 * guardline safety core: see gl_core.h for the contract.
 *
 * Copyright 2026 guardline authors. MIT licence.
 */
#include "gl_core.h"
#include "gl_core_internal.h"

#include <string.h>

static uint32_t next_nonce(gl_core_t *c)
{
    /* xorshift32; the nonce only has to be unpredictable to a stuck loop */
    uint32_t x = c->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    c->rng = x ? x : 0x6D2B79F5u;
    return c->rng;
}

void gli_set_state(gl_core_t *c, uint32_t s, uint64_t now)
{
    if (c->state != s) {
        c->state = s;
        c->state_since = now;
    }
}

void gli_set_outputs(gl_core_t *c, uint32_t out, uint64_t now)
{
    if (c->outputs != out) {
        /* feedback is checked against the POWER line only */
        if ((c->outputs ^ out) & GL_OUT_POWER)
            c->outputs_changed_at = now;
        c->outputs = out;
    }
}

uint32_t gl_active_causes(const gl_core_t *c)
{
    return c->conditions | c->faults;
}

static void record(gl_core_t *c, uint32_t cause, uint64_t now)
{
    unsigned n = c->history_len < GL_HISTORY ? c->history_len : GL_HISTORY - 1;
    memmove(&c->history[1], &c->history[0], n * sizeof c->history[0]);
    c->history[0].at_ns = now;
    c->history[0].cause = cause;
    c->history[0].all_causes = gl_active_causes(c) | cause;
    if (c->history_len < GL_HISTORY)
        c->history_len++;
    c->stops++;
}

/* Begin a stop for "cause". Only RUN and STOPPING can be stopped; once
 * stopped, the first-out cause stays latched until reset. */
void gli_stop(gl_core_t *c, uint32_t cause, uint32_t cat, uint64_t now)
{
    if (c->state == GL_STATE_RUN) {
        c->latched = cause;
        c->latched_all = gl_active_causes(c) | cause;
        record(c, cause, now);
        if (cat == 1) {
            gli_set_state(c, GL_STATE_STOPPING, now);
            c->stopping_until = now + GL_MS(c->cfg.cat1_ms);
            gli_set_outputs(c, GL_OUT_POWER | GL_OUT_STOPREQ, now);
            return;
        }
        gli_set_state(c, GL_STATE_STOPPED, now);
        gli_set_outputs(c, GL_OUT_STOPREQ, now);
    } else if (c->state == GL_STATE_STOPPING && cat == 0) {
        /* a category 0 cause cuts the ramp short; first-out is unchanged */
        gli_set_state(c, GL_STATE_STOPPED, now);
        gli_set_outputs(c, GL_OUT_STOPREQ, now);
    }
}

static void fault(gl_core_t *c, uint32_t cause, uint64_t now)
{
    c->faults |= cause;
    if (c->state != GL_STATE_FAULT) {
        if (c->state == GL_STATE_RUN || c->state == GL_STATE_STOPPING)
            record(c, cause, now);
        c->latched = cause;
        c->latched_all = gl_active_causes(c);
        gli_set_state(c, GL_STATE_FAULT, now);
        gli_set_outputs(c, GL_OUT_STOPREQ, now);
    }
}

void gl_core_init(gl_core_t *c, const gl_config_t *cfg, uint64_t now, uint32_t seed)
{
    memset(c, 0, sizeof *c);
    c->cfg = *cfg;
    c->rng = seed ? seed : 0x1234567u;
    c->state = GL_STATE_STOPPED;
    c->state_since = now;
    c->latched = GL_CAUSE_POWER_UP;
    c->latched_all = GL_CAUSE_POWER_UP | GL_CAUSE_NO_CHANNEL;
    c->conditions = GL_CAUSE_NO_CHANNEL;
    c->outputs = GL_OUT_STOPREQ;
    c->outputs_changed_at = now;
    c->hb_expired = 1;
}

static void check_feedback(gl_core_t *c, uint64_t now)
{
    if (!c->cfg.use_feedback || !c->inputs_valid)
        return;
    int want_open = !(c->outputs & GL_OUT_POWER);
    int is_open = (c->inputs & GL_IN_FB_OPEN) != 0;
    if (want_open == is_open) {
        c->faults &= ~GL_CAUSE_FEEDBACK;
        return;
    }
    if (now - c->outputs_changed_at >= GL_MS(c->cfg.feedback_ms))
        fault(c, GL_CAUSE_FEEDBACK, now);
}

static void check_mismatch(gl_core_t *c, uint64_t now)
{
    if (c->mismatch && now - c->mismatch_since >= GL_MS(c->cfg.discrepancy_ms)) {
        if (!(c->faults & GL_CAUSE_ESTOP_MISMATCH))
            c->cycle_open_seen = 0; /* a new fault: the circuit must prove itself again */
        fault(c, GL_CAUSE_ESTOP_MISMATCH, now);
    }
}

void gl_on_timer(gl_core_t *c, uint64_t now)
{
    check_mismatch(c, now);
    check_feedback(c, now);

    if (c->claimed && !c->hb_expired &&
        now >= c->last_permit_ns + GL_MS(c->cfg.hb_timeout_ms)) {
        c->hb_expired = 1;
        c->clear_streak = 0;
        gli_stop(c, GL_CAUSE_HEARTBEAT_LATE, c->cfg.vision_stop_cat, now);
    }

    if (c->state == GL_STATE_STOPPING && now >= c->stopping_until) {
        gli_set_state(c, GL_STATE_STOPPED, now);
        gli_set_outputs(c, GL_OUT_STOPREQ, now);
    }
    /* the output may have just changed; its feedback window starts now */
    check_feedback(c, now);
}

static uint64_t min64(uint64_t a, uint64_t b) { return a < b ? a : b; }

uint64_t gl_next_deadline(const gl_core_t *c, uint64_t now)
{
    uint64_t d = GL_NEVER;
    if (c->claimed && !c->hb_expired)
        d = min64(d, c->last_permit_ns + GL_MS(c->cfg.hb_timeout_ms));
    if (c->state == GL_STATE_STOPPING)
        d = min64(d, c->stopping_until);
    if (c->mismatch && !(c->faults & GL_CAUSE_ESTOP_MISMATCH))
        d = min64(d, c->mismatch_since + GL_MS(c->cfg.discrepancy_ms));
    if (c->cfg.use_feedback && c->inputs_valid) {
        uint64_t fb = c->outputs_changed_at + GL_MS(c->cfg.feedback_ms);
        int want_open = !(c->outputs & GL_OUT_POWER);
        int is_open = (c->inputs & GL_IN_FB_OPEN) != 0;
        if (want_open != is_open && fb > now)
            d = min64(d, fb);
    }
    /* a deadline already in the past still has to be serviced */
    return d;
}

void gl_on_inputs(gl_core_t *c, uint32_t in, uint64_t now)
{
    uint32_t prev = c->inputs;
    int first = !c->inputs_valid;
    c->inputs = in;
    c->inputs_valid = 1;
    c->faults &= ~GL_CAUSE_HW_ERROR;

    int a = (in & GL_IN_ESTOP_A_OK) != 0;
    int b = (in & GL_IN_ESTOP_B_OK) != 0;

    /* Either channel opening is a stop. Both must agree within the
     * discrepancy window, or the circuit itself is broken (Category 3). */
    if (a != b) {
        if (!c->mismatch) {
            c->mismatch = 1;
            c->mismatch_since = now;
        }
    } else {
        c->mismatch = 0;
        /* Agreement alone does not clear a discrepancy fault: a channel
         * stuck in the healthy state (welded contact, short) agrees with
         * the other one as soon as that one closes again. The fault clears
         * only after both channels have been seen open together and then
         * closed together, i.e. the e-stop was pressed and released and
         * both channels followed. */
#ifndef GL_ABLATE_MISMATCH_LATCH
        if (!a && !b)
            c->cycle_open_seen = 1;
        if (a && b && c->cycle_open_seen)
            c->faults &= ~GL_CAUSE_ESTOP_MISMATCH;
#else
        /* tools/build-ablation.sh only, never installed: agreement alone
         * clears the discrepancy fault, so a welded contact passes */
        if (a && b)
            c->faults &= ~GL_CAUSE_ESTOP_MISMATCH;
#endif
    }

    if (!a || !b) {
        c->conditions |= GL_CAUSE_ESTOP_PRESSED;
        gli_stop(c, GL_CAUSE_ESTOP_PRESSED, c->cfg.estop_stop_cat, now);
    } else {
        c->conditions &= ~GL_CAUSE_ESTOP_PRESSED;
    }

    if (c->cfg.use_door) {
        if (!(in & GL_IN_DOOR_OK)) {
            c->conditions |= GL_CAUSE_DOOR_OPEN;
            gli_stop(c, GL_CAUSE_DOOR_OPEN, c->cfg.estop_stop_cat, now);
        } else {
            c->conditions &= ~GL_CAUSE_DOOR_OPEN;
        }
    }

    /* Reset acts on release, after a deliberate press (not a bounce and
     * not a button jammed down). */
    int rs = (in & GL_IN_RESET) != 0;
    int was = !first && (prev & GL_IN_RESET);
    if (rs && first) {
        /* held at power-up: never treat as a press */
        c->reset_held = 0;
    } else if (rs && !was) {
        c->reset_held = 1;
        c->reset_pressed_at = now;
    } else if (!rs && was && c->reset_held) {
        uint64_t held = now - c->reset_pressed_at;
        c->reset_held = 0;
        if (held >= GL_MS(c->cfg.reset_hold_min_ms) &&
            held <= GL_MS(c->cfg.reset_hold_max_ms))
            (void)gl_request_reset(c, GL_SRC_BUTTON, now);
    }

    gl_on_timer(c, now);
}

void gl_on_hw_error(gl_core_t *c, uint64_t now)
{
    c->inputs_valid = 0;
    fault(c, GL_CAUSE_HW_ERROR, now);
}

void gl_on_hw_ok(gl_core_t *c, uint64_t now)
{
    (void)now;
    c->faults &= ~GL_CAUSE_HW_ERROR;
}

int gl_claim(gl_core_t *c, uint32_t pid, const char *name, uint64_t now,
             gl_claim_reply_t *reply)
{
    if (c->claimed)
        return GL_ERR_BUSY;
    c->claimed = 1;
    c->owner_pid = pid;
    memset(c->owner_name, 0, sizeof c->owner_name);
    if (name)
        strncpy(c->owner_name, name, sizeof c->owner_name - 1);
    c->conditions &= ~GL_CAUSE_NO_CHANNEL;
    c->have_seq = 0;
    c->last_seq = 0;
    c->clear_streak = 0;
    c->hb_expired = 0;
    c->last_permit_ns = now; /* first permit is due within one timeout */
    c->nonce = next_nonce(c);
    if (reply) {
        memset(reply, 0, sizeof *reply);
        reply->nonce = c->nonce;
        reply->hb_timeout_ms = c->cfg.hb_timeout_ms;
        reply->max_frame_age_ms = c->cfg.max_frame_age_ms;
    }
    return GL_OK;
}

void gl_release(gl_core_t *c, uint32_t pid, uint64_t now)
{
    if (!c->claimed || c->owner_pid != pid)
        return;
    c->claimed = 0;
    c->owner_pid = 0;
    c->hb_expired = 1;
    c->clear_streak = 0;
    c->conditions |= GL_CAUSE_NO_CHANNEL;
    c->conditions &= ~(GL_CAUSE_ZONE_OCCUPIED | GL_CAUSE_VIEW_BLIND);
    /* Restart cap: a vision process that keeps dying is not watching the zone
     * in any useful way. After vision_loss_cap losses inside the window the
     * driver holds the cell stopped; only a driver restart clears it. */
    uint32_t cap = c->cfg.vision_loss_cap;
    if (cap && c->cfg.vision_loss_window_ms) {
        c->loss_ns[c->loss_head % cap] = now ? now : 1;
        c->loss_head++;
        uint64_t oldest = c->loss_ns[c->loss_head % cap];
        uint64_t win = (uint64_t)c->cfg.vision_loss_window_ms * 1000000u;
        if (c->loss_head >= cap && oldest && now - oldest <= win)
            c->conditions |= GL_CAUSE_VISION_ABANDONED;
    }
    gli_stop(c, GL_CAUSE_CHANNEL_CLOSED, 0, now);
}

static int permit_valid(const gl_core_t *c, const gl_permit_t *p, uint64_t now)
{
    if (c->have_seq && p->seq <= c->last_seq)
        return 0;
    if (p->response != gl_respond(c->nonce, p->seq))
        return 0;
    if (p->frame_ns > now || p->decided_ns < p->frame_ns || p->decided_ns > now)
        return 0;
    if (now - p->frame_ns > GL_MS(c->cfg.max_frame_age_ms))
        return 0;
    return 1;
}

int gl_on_permit(gl_core_t *c, const gl_permit_t *p, uint64_t now,
                 gl_permit_reply_t *reply)
{
    int rc = GL_OK;
    if (!c->claimed)
        return GL_ERR_NO_CHANNEL;

    /* service an overdue deadline first: a late permit must not hide the
     * fact that the deadline passed */
    gl_on_timer(c, now);

    if (!permit_valid(c, p, now)) {
        c->permits_rejected++;
        c->clear_streak = 0;
        gli_stop(c, GL_CAUSE_PERMIT_INVALID, c->cfg.vision_stop_cat, now);
        rc = GL_ERR_REJECTED;
    } else {
        int view_ok = (p->flags & GL_PERMIT_VIEW_OK) != 0;
        int clear = view_ok && (p->flags & GL_PERMIT_ZONE_CLEAR);
        c->have_seq = 1;
        c->last_seq = p->seq;
        c->last_permit_ns = now;
        c->last_frame_ns = p->frame_ns;
        c->hb_expired = 0;
        c->permits_ok++;
        c->occupants = p->occupants;

        c->conditions &= ~(GL_CAUSE_ZONE_OCCUPIED | GL_CAUSE_VIEW_BLIND);
        if (!view_ok)
            c->conditions |= GL_CAUSE_VIEW_BLIND;
        else if (!clear)
            c->conditions |= GL_CAUSE_ZONE_OCCUPIED;

        if (!view_ok)
            gli_stop(c, GL_CAUSE_VIEW_BLIND, c->cfg.vision_stop_cat, now);
        else if (!clear)
            gli_stop(c, GL_CAUSE_ZONE_OCCUPIED, c->cfg.vision_stop_cat, now);

        c->clear_streak = clear ? c->clear_streak + 1 : 0;
    }

    c->nonce = next_nonce(c);
    if (reply) {
        memset(reply, 0, sizeof *reply);
        reply->nonce = c->nonce;
        reply->state = c->state;
        reply->accepted = rc == GL_OK;
        reply->latched = c->state == GL_STATE_RUN ? 0 : c->latched;
        reply->deadline_ns = c->last_permit_ns + GL_MS(c->cfg.hb_timeout_ms);
    }
    return rc;
}
