/* Unit tests for the safety core: vision channel, stops, reset, status. */
#include "gl_test.h"
#include "core_rig.h"

#include <string.h>

static void powers_up_stopped(void)
{
    rig_t r;
    rig_init(&r);
    CHECK_EQ(r.c.state, GL_STATE_STOPPED);
    CHECK_EQ(r.c.latched, GL_CAUSE_POWER_UP);
    CHECK(!(r.c.outputs & GL_OUT_POWER));
    CHECK_EQ(gl_request_reset(&r.c, GL_SRC_PANEL, r.now), GL_ERR_NOT_READY);
    inputs(&r, HEALTHY);
    CHECK_EQ(gl_reset_blocker(&r.c), GL_CAUSE_NO_CHANNEL);
}

static void happy_path_reaches_run(void)
{
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    CHECK_EQ(r.c.state, GL_STATE_RUN);
    CHECK(r.c.outputs & GL_OUT_POWER);
    CHECK(!(r.c.outputs & GL_OUT_STOPREQ));
    /* steady permits keep it running */
    for (int i = 0; i < 100; i++) {
        advance(&r, 83);
        CHECK_EQ(permit(&r, CLEAR), GL_OK);
    }
    CHECK_EQ(r.c.state, GL_STATE_RUN);
}

static void reset_needs_consecutive_clear_frames(void)
{
    rig_t r;
    rig_init(&r);
    inputs(&r, HEALTHY);
    claim(&r);
    advance(&r, 80);
    permit(&r, CLEAR);
    advance(&r, 80);
    permit(&r, CLEAR);
    CHECK_EQ(gl_request_reset(&r.c, GL_SRC_PANEL, r.now), GL_ERR_NOT_READY);
    CHECK_EQ(gl_reset_blocker(&r.c), GL_CAUSE_ZONE_OCCUPIED);
    advance(&r, 80);
    permit(&r, OCCUPIED);
    advance(&r, 80);
    permit(&r, CLEAR);
    advance(&r, 80);
    permit(&r, CLEAR);
    CHECK_EQ(gl_request_reset(&r.c, GL_SRC_PANEL, r.now), GL_ERR_NOT_READY);
    advance(&r, 80);
    permit(&r, CLEAR);
    CHECK_EQ(gl_request_reset(&r.c, GL_SRC_PANEL, r.now), GL_OK);
}

static void person_in_zone_stops_at_once(void)
{
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    advance(&r, 80);
    uint64_t t = r.now;
    permit(&r, OCCUPIED);
    CHECK_EQ(r.c.state, GL_STATE_STOPPED);
    CHECK_EQ(r.c.state_since, t);
    CHECK(!(r.c.outputs & GL_OUT_POWER));
    CHECK_EQ(r.c.latched, GL_CAUSE_ZONE_OCCUPIED);
    /* leaving the zone does not restart the machine */
    for (int i = 0; i < 10; i++) {
        advance(&r, 80);
        permit(&r, CLEAR);
        relays_follow(&r);
    }
    CHECK_EQ(r.c.state, GL_STATE_STOPPED);
    CHECK_EQ(gl_request_reset(&r.c, GL_SRC_PANEL, r.now), GL_OK);
    CHECK_EQ(r.c.state, GL_STATE_RUN);
}

static void reset_refused_while_person_present(void)
{
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    advance(&r, 80);
    permit(&r, OCCUPIED);
    relays_follow(&r);
    CHECK_EQ(gl_request_reset(&r.c, GL_SRC_PANEL, r.now), GL_ERR_NOT_READY);
    CHECK_EQ(gl_reset_blocker(&r.c), GL_CAUSE_ZONE_OCCUPIED);
    CHECK(!gl_reset_ready(&r.c));
}

static void heartbeat_deadline_is_exact(void)
{
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    advance(&r, 50);
    permit(&r, CLEAR);
    uint64_t last = r.now;
    CHECK_EQ(gl_next_deadline(&r.c, r.now), last + GL_MS(200));
    r.now = last + GL_MS(200) - 1;
    gl_on_timer(&r.c, r.now);
    CHECK_EQ(r.c.state, GL_STATE_RUN);
    r.now = last + GL_MS(200);
    gl_on_timer(&r.c, r.now);
    CHECK_EQ(r.c.state, GL_STATE_STOPPED);
    CHECK_EQ(r.c.latched, GL_CAUSE_HEARTBEAT_LATE);
    CHECK(!(r.c.outputs & GL_OUT_POWER));
}

static void late_permit_still_counts_as_late(void)
{
    /* the timer fired late (a loaded system); the permit that arrives
     * after the deadline must not paper over the miss */
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    r.now += GL_MS(260);
    permit(&r, CLEAR);
    CHECK_EQ(r.c.state, GL_STATE_STOPPED);
    CHECK_EQ(r.c.latched, GL_CAUSE_HEARTBEAT_LATE);
}

static void replayed_permit_is_rejected(void)
{
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    advance(&r, 80);
    CHECK_EQ(permit_ex(&r, CLEAR, 20, r.seq, 1), GL_ERR_REJECTED);
    CHECK_EQ(r.c.state, GL_STATE_STOPPED);
    CHECK_EQ(r.c.latched, GL_CAUSE_PERMIT_INVALID);
    CHECK_EQ(r.c.permits_rejected, 1);
}

static void wrong_response_is_rejected(void)
{
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    advance(&r, 80);
    CHECK_EQ(permit_ex(&r, CLEAR, 20, ++r.seq, 0), GL_ERR_REJECTED);
    CHECK_EQ(r.c.latched, GL_CAUSE_PERMIT_INVALID);
    /* the reply carried a fresh nonce, so the client can recover */
    advance(&r, 80);
    CHECK_EQ(permit(&r, CLEAR), GL_OK);
}

static void stale_frame_is_rejected(void)
{
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    advance(&r, 80);
    CHECK_EQ(permit_ex(&r, CLEAR, 301, ++r.seq, 1), GL_ERR_REJECTED);
    CHECK_EQ(r.c.state, GL_STATE_STOPPED);
}

static void frame_from_future_is_rejected(void)
{
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    advance(&r, 80);
    gl_permit_t p = {0};
    p.seq = ++r.seq;
    p.response = gl_respond(r.nonce, p.seq);
    p.flags = CLEAR;
    p.frame_ns = r.now + 1;
    p.decided_ns = r.now + 1;
    CHECK_EQ(gl_on_permit(&r.c, &p, r.now, 0), GL_ERR_REJECTED);
}

static void blind_camera_stops(void)
{
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    advance(&r, 80);
    permit(&r, GL_PERMIT_ZONE_CLEAR); /* claims clear but view not OK */
    CHECK_EQ(r.c.state, GL_STATE_STOPPED);
    CHECK_EQ(r.c.latched, GL_CAUSE_VIEW_BLIND);
    CHECK(gl_active_causes(&r.c) & GL_CAUSE_VIEW_BLIND);
    CHECK(!(gl_active_causes(&r.c) & GL_CAUSE_ZONE_OCCUPIED));
}

static void vision_process_closing_stops(void)
{
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    advance(&r, 10);
    gl_release(&r.c, 100, r.now);
    CHECK_EQ(r.c.state, GL_STATE_STOPPED);
    CHECK_EQ(r.c.latched, GL_CAUSE_CHANNEL_CLOSED);
    CHECK(gl_active_causes(&r.c) & GL_CAUSE_NO_CHANNEL);
    relays_follow(&r);
    CHECK_EQ(gl_next_deadline(&r.c, r.now), GL_NEVER);
    /* a stranger's close does nothing */
    rig_t q;
    rig_init(&q);
    bring_up(&q);
    gl_release(&q.c, 999, q.now);
    CHECK_EQ(q.c.state, GL_STATE_RUN);
}

static void only_one_vision_channel(void)
{
    rig_t r;
    rig_init(&r);
    claim(&r);
    CHECK_EQ(gl_claim(&r.c, 7, "imposter", r.now, 0), GL_ERR_BUSY);
    CHECK_EQ(r.c.owner_pid, 100);
}

static void permit_without_claim_refused(void)
{
    rig_t r;
    rig_init(&r);
    gl_permit_t p = {0};
    CHECK_EQ(gl_on_permit(&r.c, &p, r.now, 0), GL_ERR_NO_CHANNEL);
}

static void first_out_is_kept(void)
{
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    advance(&r, 50);
    permit(&r, OCCUPIED);
    r.now += GL_MS(5);
    inputs(&r, r.in & ~(GL_IN_ESTOP_A_OK | GL_IN_ESTOP_B_OK));
    CHECK_EQ(r.c.latched, GL_CAUSE_ZONE_OCCUPIED);
    uint32_t act = gl_active_causes(&r.c);
    CHECK(act & GL_CAUSE_ZONE_OCCUPIED);
    CHECK(act & GL_CAUSE_ESTOP_PRESSED);
    CHECK_EQ(r.c.history_len, 1);
}

static void operator_stop(void)
{
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    CHECK_EQ(gl_operator_stop(&r.c, r.now), GL_OK);
    CHECK_EQ(r.c.latched, GL_CAUSE_OPERATOR_STOP);
    CHECK_EQ(gl_operator_stop(&r.c, r.now), GL_ERR_STATE);
}

/* restart cap: the 5th vision loss inside a minute holds the cell stopped,
 * through new claims, clear permits and resets; 4 losses spread out do not */
static void vision_restart_cap(void)
{
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    for (int i = 0; i < 4; i++) {
        gl_release(&r.c, 100, r.now);
        r.now += GL_MS(20000);
        claim(&r);
    }
    CHECK(!(gl_active_causes(&r.c) & GL_CAUSE_VISION_ABANDONED)); /* 4: under the cap */
    for (int i = 0; i < 4; i++) {
        gl_release(&r.c, 100, r.now);
        r.now += GL_MS(1000);
        claim(&r);
    }
    gl_release(&r.c, 100, r.now);
    CHECK(gl_active_causes(&r.c) & GL_CAUSE_VISION_ABANDONED);
    relays_follow(&r);
    claim(&r);
    for (int i = 0; i < 5; i++) {
        advance(&r, 50);
        permit(&r, CLEAR);
    }
    CHECK(gl_request_reset(&r.c, GL_SRC_PANEL, r.now) != GL_OK);
    CHECK(r.c.state != GL_STATE_RUN);
    CHECK(gl_active_causes(&r.c) & GL_CAUSE_VISION_ABANDONED);
}

static void history_newest_first(void)
{
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    gl_operator_stop(&r.c, r.now);
    relays_follow(&r);
    for (int i = 0; i < 3; i++) {
        advance(&r, 50);
        permit(&r, CLEAR);
    }
    gl_request_reset(&r.c, GL_SRC_PANEL, r.now);
    relays_follow(&r);
    advance(&r, 50);
    permit(&r, OCCUPIED);
    gl_status_t s;
    gl_core_status(&r.c, r.now, &s);
    CHECK_EQ(s.history_len, 2);
    CHECK_EQ(s.history[0].cause, GL_CAUSE_ZONE_OCCUPIED);
    CHECK_EQ(s.history[1].cause, GL_CAUSE_OPERATOR_STOP);
    CHECK_EQ(s.stops, 2);
}

static void config_check_catches_nonsense(void)
{
    gl_config_t cfg;
    gl_config_defaults(&cfg);
    CHECK(gl_config_check(&cfg) == 0);
    cfg.hb_timeout_ms = 1;
    CHECK(gl_config_check(&cfg) != 0);
    gl_config_defaults(&cfg);
    cfg.vision_stop_cat = 2;
    CHECK(gl_config_check(&cfg) != 0);
    gl_config_defaults(&cfg);
    cfg.reset_clear_permits = 0;
    CHECK(gl_config_check(&cfg) != 0);
}

static void text_commands(void)
{
    CHECK_EQ(gl_parse_command("reset\n", 6), GL_TEXT_RESET);
    CHECK_EQ(gl_parse_command("ack", 3), GL_TEXT_ACK);
    CHECK_EQ(gl_parse_command("  stop \r\n", 9), GL_TEXT_STOP);
    CHECK_EQ(gl_parse_command("reset now", 9), GL_TEXT_BAD);
    CHECK_EQ(gl_parse_command("run", 3), GL_TEXT_BAD);
    CHECK_EQ(gl_parse_command("", 0), GL_TEXT_BAD);
}

static void status_text_names_the_cause(void)
{
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    advance(&r, 50);
    permit(&r, OCCUPIED);
    gl_status_t s;
    gl_core_status(&r.c, r.now, &s);
    char buf[2048];
    int n = gl_format_status(&s, buf, sizeof buf);
    CHECK(n > 0 && n < (int)sizeof buf);
    CHECK(strstr(buf, "state     STOPPED zone-occupied") != 0);
    CHECK(strstr(buf, "power off") != 0);
    /* a tiny buffer must not overflow */
    char small[16];
    gl_format_status(&s, small, sizeof small);
    CHECK_EQ(strlen(small), 15);
}

/* Random event sequences. Whatever happens, the invariants hold:
 * power is on only in RUN or STOPPING; in RUN no stop condition or fault is
 * present and the heartbeat deadline has not passed. */
int main(void)
{
    RUN(powers_up_stopped);
    RUN(happy_path_reaches_run);
    RUN(reset_needs_consecutive_clear_frames);
    RUN(person_in_zone_stops_at_once);
    RUN(reset_refused_while_person_present);
    RUN(heartbeat_deadline_is_exact);
    RUN(late_permit_still_counts_as_late);
    RUN(replayed_permit_is_rejected);
    RUN(wrong_response_is_rejected);
    RUN(stale_frame_is_rejected);
    RUN(frame_from_future_is_rejected);
    RUN(blind_camera_stops);
    RUN(vision_process_closing_stops);
    RUN(only_one_vision_channel);
    RUN(permit_without_claim_refused);
    RUN(first_out_is_kept);
    RUN(operator_stop);
    RUN(vision_restart_cap);
    RUN(history_newest_first);
    RUN(config_check_catches_nonsense);
    RUN(text_commands);
    RUN(status_text_names_the_cause);
    TEST_MAIN_END();
}
