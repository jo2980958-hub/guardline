/*
 * guardline safety core: configuration defaults and checks, and the status
 * snapshot handed to clients.
 *
 * Copyright 2026 guardline authors. MIT licence.
 */
#include "gl_core.h"

#include <string.h>

void gl_config_defaults(gl_config_t *cfg)
{
    memset(cfg, 0, sizeof *cfg);
    cfg->hb_timeout_ms = 200;      /* 12 fps camera: two frames may be lost */
    cfg->max_frame_age_ms = 300;
    cfg->reset_clear_permits = 3;
    cfg->discrepancy_ms = 50;
    cfg->feedback_ms = 100;
    cfg->vision_stop_cat = 0;
    cfg->estop_stop_cat = 0;
    cfg->cat1_ms = 500;
    cfg->use_door = 1;
    cfg->use_feedback = 1;
    cfg->reset_hold_min_ms = 100;
    cfg->reset_hold_max_ms = 5000;
    cfg->vision_loss_cap = 5;           /* 5 vision deaths in a minute: give up */
    cfg->vision_loss_window_ms = 60000;
}

const char *gl_config_check(const gl_config_t *cfg)
{
#ifndef GL_ABLATE_STOP_SIDE
    if (cfg->hb_timeout_ms < 10 || cfg->hb_timeout_ms > 5000)
        return "heartbeat timeout must be 10..5000 ms";
    if (cfg->max_frame_age_ms < cfg->hb_timeout_ms / 2)
        return "max frame age is shorter than half the heartbeat timeout";
#endif /* the comparison build (tools/build-ablation.sh) runs with no deadline */
    if (cfg->vision_stop_cat > 1 || cfg->estop_stop_cat > 1)
        return "only stop categories 0 and 1 are supported";
    if ((cfg->vision_stop_cat == 1 || cfg->estop_stop_cat == 1) &&
        (cfg->cat1_ms == 0 || cfg->cat1_ms > 10000))
        return "category 1 ramp must be 1..10000 ms";
    if (cfg->reset_clear_permits == 0)
        return "reset needs at least one clear permit";
    if (cfg->discrepancy_ms == 0 || cfg->feedback_ms == 0)
        return "discrepancy and feedback windows must be non-zero";
    if (cfg->vision_loss_cap > 16)
        return "vision loss cap must be 0..16";
    if (cfg->reset_hold_min_ms >= cfg->reset_hold_max_ms)
        return "reset hold window is empty";
    return 0;
}

void gl_core_status(const gl_core_t *c, uint64_t now, gl_status_t *s)
{
    memset(s, 0, sizeof *s);
    s->state = c->state;
    s->latched = c->state == GL_STATE_RUN ? 0 : c->latched;
    s->active = gl_active_causes(c);
    s->reset_ready = (uint32_t)gl_reset_ready(c);
    s->outputs = c->outputs;
    s->inputs = c->inputs;
    s->channel_owner = c->claimed ? c->owner_pid : 0;
    s->occupants = c->occupants;
    s->now_ns = now;
    s->state_since_ns = c->state_since;
    s->last_permit_ns = c->last_permit_ns;
    s->last_frame_ns = c->last_frame_ns;
    s->permits_ok = c->permits_ok;
    s->permits_rejected = c->permits_rejected;
    s->stops = c->stops;
    s->history_len = c->history_len;
    if (c->claimed)
        memcpy(s->channel_name, c->owner_name, sizeof s->channel_name);
    memcpy(s->history, c->history, sizeof s->history);
}
