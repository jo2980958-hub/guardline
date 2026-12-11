/*
 * guardline safety core.
 *
 * The decision logic of the stop line, with no I/O and no clock of its own.
 * Every entry point takes "now" in CLOCK_MONOTONIC nanoseconds, changes the
 * state, and leaves the commanded outputs in core->outputs. The driver
 * (QNX resource manager or host adapter) owns time, GPIO and clients; it
 * calls in here, then writes core->outputs to the lines and re-arms its
 * timer for gl_next_deadline().
 *
 * Rule of the whole design: power is only ever ON in state RUN (and during
 * a category 1 stop ramp). Every other path, including the default one,
 * leaves the relays released.
 */
#ifndef GL_CORE_H
#define GL_CORE_H

#include <stdint.h>
#include "guardline/estop.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GL_NEVER UINT64_MAX
#define GL_MS(x) ((uint64_t)(x) * 1000000ull)

typedef struct {
    uint32_t hb_timeout_ms;       /* permit must be refreshed within this   */
    uint32_t max_frame_age_ms;    /* reject decisions about old frames      */
    uint32_t reset_clear_permits; /* consecutive clear permits before reset */
    uint32_t discrepancy_ms;      /* e-stop channels may disagree this long */
    uint32_t feedback_ms;         /* relay feedback must follow within this */
    uint32_t vision_stop_cat;     /* 0 or 1 (IEC 60204-1 stop category)     */
    uint32_t estop_stop_cat;      /* 0 or 1                                 */
    uint32_t cat1_ms;             /* category 1 ramp before power is cut    */
    uint32_t use_door;            /* door interlock wired                   */
    uint32_t use_feedback;        /* relay feedback (EDM) wired             */
    uint32_t reset_hold_min_ms;   /* reset button: shortest valid press     */
    uint32_t reset_hold_max_ms;   /* longer than this = stuck, ignored      */
    uint32_t vision_loss_cap;     /* this many channel losses inside ...    */
    uint32_t vision_loss_window_ms; /* ... this window abandon vision (0=off) */
} gl_config_t;

void gl_config_defaults(gl_config_t *cfg);
/* Returns 0 if the configuration is usable, else a static message. */
const char *gl_config_check(const gl_config_t *cfg);

enum {
    GL_OK = 0,
    GL_ERR_NOT_READY = -1,  /* a cause is still present                    */
    GL_ERR_FAULT = -2,      /* acknowledge the fault first                 */
    GL_ERR_STATE = -3,      /* request makes no sense in this state        */
    GL_ERR_BUSY = -4,       /* channel already claimed                     */
    GL_ERR_NO_CHANNEL = -5, /* permit without a claim                      */
    GL_ERR_REJECTED = -6,   /* permit was invalid                          */
};

typedef struct {
    gl_config_t cfg;

    uint32_t state;
    uint64_t state_since;
    uint32_t latched;     /* first-out cause of the current stop        */
    uint32_t latched_all; /* all causes present when the stop began     */
    uint32_t conditions;  /* GL_CAUSE_CONDITION_MASK bits present now   */
    uint32_t faults;      /* fault causes still present                 */

    /* vision channel */
    int      claimed;
    uint32_t owner_pid;
    char     owner_name[24];
    uint32_t nonce;
    uint32_t last_seq;
    int      have_seq;
    int      hb_expired;
    uint64_t last_permit_ns;
    uint64_t last_frame_ns;
    uint32_t clear_streak;
    uint64_t loss_ns[16];   /* ring of recent vision-channel loss times    */
    uint32_t loss_head;
    uint32_t occupants;
    uint32_t permits_ok, permits_rejected, stops;

    /* inputs */
    uint32_t inputs;
    int      inputs_valid;
    int      mismatch;
    uint64_t mismatch_since;
    int      cycle_open_seen; /* after a mismatch fault: both channels seen open together */
    int      reset_held;
    uint64_t reset_pressed_at;

    /* outputs */
    uint32_t outputs;
    uint64_t outputs_changed_at;
    uint64_t stopping_until;

    uint32_t rng;
    uint32_t history_len;
    gl_stop_record_t history[GL_HISTORY];
} gl_core_t;

void gl_core_init(gl_core_t *c, const gl_config_t *cfg, uint64_t now, uint32_t seed);

/* Inputs: the full GL_IN_* word, read after an edge interrupt or a poll. */
void gl_on_inputs(gl_core_t *c, uint32_t inputs, uint64_t now);
/* Hardware access failed / recovered. */
void gl_on_hw_error(gl_core_t *c, uint64_t now);
void gl_on_hw_ok(gl_core_t *c, uint64_t now);

/* Time passed: heartbeat deadline, category 1 ramp, discrepancy, feedback. */
void gl_on_timer(gl_core_t *c, uint64_t now);
/* Absolute time of the next thing gl_on_timer must look at, or GL_NEVER. */
uint64_t gl_next_deadline(const gl_core_t *c, uint64_t now);

/* Vision channel. */
int  gl_claim(gl_core_t *c, uint32_t pid, const char *name, uint64_t now,
              gl_claim_reply_t *reply);
void gl_release(gl_core_t *c, uint32_t pid, uint64_t now);
int  gl_on_permit(gl_core_t *c, const gl_permit_t *p, uint64_t now,
                  gl_permit_reply_t *reply);

/* Operator requests. */
int gl_request_reset(gl_core_t *c, uint32_t source, uint64_t now);
int gl_ack_fault(gl_core_t *c, uint64_t now);
int gl_operator_stop(gl_core_t *c, uint64_t now);

/* Derived state. */
uint32_t gl_active_causes(const gl_core_t *c);
int      gl_reset_ready(const gl_core_t *c);
/* Highest-priority reason a reset would be refused (one bit), 0 if ready. */
uint32_t gl_reset_blocker(const gl_core_t *c);
void     gl_core_status(const gl_core_t *c, uint64_t now, gl_status_t *out);

#ifdef __cplusplus
}
#endif
#endif
