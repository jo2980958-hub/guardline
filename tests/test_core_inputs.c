/* Unit tests for the safety core: e-stop, door, reset button, relay feedback,
 * stop category 1, and the random-event invariants. */
#include "gl_test.h"
#include "core_rig.h"

#include <string.h>

static void estop_both_channels_no_fault(void)
{
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    inputs(&r, r.in & ~GL_IN_ESTOP_A_OK);
    CHECK_EQ(r.c.state, GL_STATE_STOPPED);
    CHECK_EQ(r.c.latched, GL_CAUSE_ESTOP_PRESSED);
    relays_follow(&r);
    r.now += GL_MS(12);
    inputs(&r, r.in & ~GL_IN_ESTOP_B_OK);
    advance(&r, 100);
    CHECK_EQ(r.c.state, GL_STATE_STOPPED); /* no mismatch fault */
    /* released, but still needs a deliberate reset */
    inputs(&r, r.in | GL_IN_ESTOP_A_OK | GL_IN_ESTOP_B_OK);
    advance(&r, 50);
    permit(&r, CLEAR);
    CHECK_EQ(r.c.state, GL_STATE_STOPPED);
    CHECK_EQ(gl_request_reset(&r.c, GL_SRC_PANEL, r.now), GL_OK);
}

static void estop_channel_mismatch_faults(void)
{
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    inputs(&r, r.in & ~GL_IN_ESTOP_A_OK);
    relays_follow(&r);
    CHECK_EQ(gl_next_deadline(&r.c, r.now) <= r.now + GL_MS(50), 1);
    advance(&r, 49);
    CHECK_EQ(r.c.state, GL_STATE_STOPPED);
    advance(&r, 1);
    CHECK_EQ(r.c.state, GL_STATE_FAULT);
    CHECK_EQ(r.c.latched, GL_CAUSE_ESTOP_MISMATCH);
    CHECK_EQ(gl_request_reset(&r.c, GL_SRC_PANEL, r.now), GL_ERR_FAULT);
    CHECK_EQ(gl_ack_fault(&r.c, r.now), GL_ERR_NOT_READY);
    inputs(&r, r.in | GL_IN_ESTOP_A_OK); /* channels agree again */
    CHECK_EQ(gl_ack_fault(&r.c, r.now), GL_ERR_NOT_READY); /* agreement is not enough */
    /* press and release the e-stop: both channels must follow */
    inputs(&r, r.in & ~(GL_IN_ESTOP_A_OK | GL_IN_ESTOP_B_OK));
    CHECK_EQ(gl_ack_fault(&r.c, r.now), GL_ERR_NOT_READY); /* still pressed */
    r.now += GL_MS(5);
    inputs(&r, r.in | GL_IN_ESTOP_A_OK | GL_IN_ESTOP_B_OK);
    CHECK_EQ(gl_ack_fault(&r.c, r.now), GL_OK);
    CHECK_EQ(r.c.state, GL_STATE_STOPPED);
    advance(&r, 50);
    permit(&r, CLEAR);
    CHECK_EQ(gl_request_reset(&r.c, GL_SRC_PANEL, r.now), GL_OK);
}

static void mismatch_at_power_up_faults(void)
{
    rig_t r;
    rig_init(&r);
    inputs(&r, HEALTHY & ~GL_IN_ESTOP_B_OK);
    advance(&r, 60);
    CHECK_EQ(r.c.state, GL_STATE_FAULT);
}

static void door_open_stops(void)
{
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    inputs(&r, r.in & ~GL_IN_DOOR_OK);
    CHECK_EQ(r.c.state, GL_STATE_STOPPED);
    CHECK_EQ(r.c.latched, GL_CAUSE_DOOR_OPEN);
    relays_follow(&r);
    advance(&r, 50);
    permit(&r, CLEAR);
    CHECK_EQ(gl_request_reset(&r.c, GL_SRC_PANEL, r.now), GL_ERR_NOT_READY);
    CHECK_EQ(gl_reset_blocker(&r.c), GL_CAUSE_DOOR_OPEN);
}

static void door_ignored_when_not_wired(void)
{
    gl_config_t cfg;
    gl_config_defaults(&cfg);
    cfg.use_door = 0;
    rig_t r;
    rig_init_cfg(&r, &cfg);
    inputs(&r, HEALTHY & ~GL_IN_DOOR_OK);
    claim(&r);
    for (int i = 0; i < 3; i++) {
        advance(&r, 80);
        permit(&r, CLEAR);
    }
    CHECK_EQ(gl_request_reset(&r.c, GL_SRC_PANEL, r.now), GL_OK);
}

/* drive to the point where only a reset is missing */
static void ready_for_reset(rig_t *r)
{
    bring_up(r);
    advance(r, 50);
    permit(r, OCCUPIED);
    relays_follow(r);
    for (int i = 0; i < 3; i++) {
        advance(r, 50);
        permit(r, CLEAR);
    }
}

static void reset_button_acts_on_release(void)
{
    rig_t r;
    rig_init(&r);
    ready_for_reset(&r);
    inputs(&r, r.in | GL_IN_RESET);
    CHECK_EQ(r.c.state, GL_STATE_STOPPED); /* pressing does nothing */
    r.now += GL_MS(150);
    permit(&r, CLEAR);
    inputs(&r, r.in & ~GL_IN_RESET);
    CHECK_EQ(r.c.state, GL_STATE_RUN);
}

static void reset_button_bounce_ignored(void)
{
    rig_t r;
    rig_init(&r);
    ready_for_reset(&r);
    inputs(&r, r.in | GL_IN_RESET);
    r.now += GL_MS(20);
    inputs(&r, r.in & ~GL_IN_RESET);
    CHECK_EQ(r.c.state, GL_STATE_STOPPED);
}

static void reset_button_stuck_ignored(void)
{
    rig_t r;
    rig_init(&r);
    ready_for_reset(&r);
    inputs(&r, r.in | GL_IN_RESET);
    for (int i = 0; i < 70; i++) {
        advance(&r, 80);
        permit(&r, CLEAR);
    }
    inputs(&r, r.in & ~GL_IN_RESET);
    CHECK_EQ(r.c.state, GL_STATE_STOPPED);
}

static void reset_button_held_at_power_up_ignored(void)
{
    rig_t r;
    rig_init(&r);
    inputs(&r, HEALTHY | GL_IN_RESET);
    claim(&r);
    for (int i = 0; i < 3; i++) {
        advance(&r, 80);
        permit(&r, CLEAR);
    }
    inputs(&r, HEALTHY);
    CHECK_EQ(r.c.state, GL_STATE_STOPPED);
}

static void relay_that_never_pulls_in_faults(void)
{
    rig_t r;
    rig_init(&r);
    inputs(&r, HEALTHY);
    claim(&r);
    for (int i = 0; i < 3; i++) {
        advance(&r, 80);
        permit(&r, CLEAR);
    }
    CHECK_EQ(gl_request_reset(&r.c, GL_SRC_PANEL, r.now), GL_OK);
    /* feedback still says "released" */
    CHECK_EQ(gl_next_deadline(&r.c, r.now), r.now + GL_MS(100));
    advance(&r, 99);
    CHECK_EQ(r.c.state, GL_STATE_RUN);
    advance(&r, 1);
    CHECK_EQ(r.c.state, GL_STATE_FAULT);
    CHECK_EQ(r.c.latched, GL_CAUSE_FEEDBACK);
    CHECK(!(r.c.outputs & GL_OUT_POWER));
}

static void welded_relay_faults_after_stop(void)
{
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    advance(&r, 50);
    permit(&r, OCCUPIED);
    /* relays do NOT follow: feedback still reports "closed" */
    advance(&r, 100);
    CHECK_EQ(r.c.state, GL_STATE_FAULT);
    CHECK_EQ(r.c.latched, GL_CAUSE_FEEDBACK);
    CHECK_EQ(gl_ack_fault(&r.c, r.now), GL_ERR_NOT_READY);
}

static void welded_relay_blocks_reset(void)
{
    gl_config_t cfg;
    gl_config_defaults(&cfg);
    rig_t r;
    rig_init_cfg(&r, &cfg);
    claim(&r);
    inputs(&r, HEALTHY & ~GL_IN_FB_OPEN); /* contact closed while power is off */
    CHECK_EQ(gl_reset_blocker(&r.c) != 0, 1);
    CHECK_EQ(gl_request_reset(&r.c, GL_SRC_PANEL, r.now) != GL_OK, 1);
}

static void category1_ramps_then_cuts_power(void)
{
    gl_config_t cfg;
    gl_config_defaults(&cfg);
    cfg.vision_stop_cat = 1;
    cfg.cat1_ms = 500;
    rig_t r;
    rig_init_cfg(&r, &cfg);
    bring_up(&r);
    advance(&r, 50);
    uint64_t t = r.now;
    permit(&r, OCCUPIED);
    CHECK_EQ(r.c.state, GL_STATE_STOPPING);
    CHECK(r.c.outputs & GL_OUT_POWER);
    CHECK(r.c.outputs & GL_OUT_STOPREQ);
    CHECK_EQ(gl_next_deadline(&r.c, r.now) <= t + GL_MS(500), 1);
    /* keep permits coming so only the ramp timer matters */
    for (int i = 0; i < 6; i++) {
        advance(&r, 80);
        permit(&r, OCCUPIED);
    }
    CHECK_EQ(r.c.state, GL_STATE_STOPPING);
    r.now = t + GL_MS(500);
    gl_on_timer(&r.c, r.now);
    CHECK_EQ(r.c.state, GL_STATE_STOPPED);
    CHECK(!(r.c.outputs & GL_OUT_POWER));
}

static void estop_cuts_a_category1_ramp_short(void)
{
    gl_config_t cfg;
    gl_config_defaults(&cfg);
    cfg.vision_stop_cat = 1;
    rig_t r;
    rig_init_cfg(&r, &cfg);
    bring_up(&r);
    advance(&r, 50);
    permit(&r, OCCUPIED);
    CHECK_EQ(r.c.state, GL_STATE_STOPPING);
    r.now += GL_MS(10);
    inputs(&r, r.in & ~(GL_IN_ESTOP_A_OK | GL_IN_ESTOP_B_OK));
    CHECK_EQ(r.c.state, GL_STATE_STOPPED);
    CHECK(!(r.c.outputs & GL_OUT_POWER));
    CHECK_EQ(r.c.latched, GL_CAUSE_ZONE_OCCUPIED); /* first-out kept */
}

static void invariants_hold_under_random_events(void)
{
    gl_config_t cfg;
    gl_config_defaults(&cfg);
    cfg.vision_stop_cat = 1;
    cfg.vision_loss_cap = 0; /* random releases would trip the restart cap */
    rig_t r;
    rig_init_cfg(&r, &cfg);
    uint32_t x = 2463534242u;
    int runs = 0;
    for (int step = 0; step < 200000; step++) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        r.now += GL_MS(x % 60) + (x >> 20);
        gl_on_timer(&r.c, r.now);
        switch ((x >> 8) % 12) {
        case 0: case 1: case 2: case 3:
            if (!r.c.claimed) claim(&r);
            permit(&r, CLEAR);
            break;
        case 4: permit(&r, (x & 0x10000) ? OCCUPIED : 0); break;
        case 5: permit_ex(&r, CLEAR, (x >> 4) % 400, ++r.seq, (x & 3) != 0); break;
        case 6: inputs(&r, (x >> 12) & 0x1f); break;
        case 7: inputs(&r, HEALTHY); relays_follow(&r); break;
        case 8: gl_request_reset(&r.c, GL_SRC_PANEL, r.now); relays_follow(&r); break;
        case 9: gl_ack_fault(&r.c, r.now); break;
        case 10: if ((x & 0xff) == 0) gl_release(&r.c, 100, r.now); break;
        case 11: relays_follow(&r); break;
        }
        if (r.c.state == GL_STATE_RUN)
            runs++;
        if (r.c.outputs & GL_OUT_POWER)
            CHECK(r.c.state == GL_STATE_RUN || r.c.state == GL_STATE_STOPPING);
        if (r.c.state == GL_STATE_RUN) {
            CHECK_EQ(r.c.conditions, 0);
            CHECK_EQ(r.c.faults, 0);
            CHECK(r.c.claimed);
            CHECK(r.now < r.c.last_permit_ns + GL_MS(cfg.hb_timeout_ms));
        }
    }
    CHECK(runs > 1000); /* the random walk did reach RUN often */
}

/* Review probe P5: channel A welded shut (always reads healthy). Opening B
 * alone faults; closing B again must not let the machine run on one
 * known-bad channel. Only after a press that both channels follow (the weld
 * repaired) can the fault be acknowledged. */
static void welded_channel_cannot_be_acked_away(void)
{
    rig_t r;
    rig_init(&r);
    bring_up(&r);
    inputs(&r, r.in & ~GL_IN_ESTOP_B_OK); /* operator presses: only B opens */
    relays_follow(&r);
    advance(&r, 60);
    CHECK_EQ(r.c.state, GL_STATE_FAULT);
    inputs(&r, r.in | GL_IN_ESTOP_B_OK); /* released */
    for (int i = 0; i < 3; i++) {
        advance(&r, 50);
        permit(&r, CLEAR);
    }
    CHECK_EQ(gl_ack_fault(&r.c, r.now), GL_ERR_NOT_READY);
    CHECK_EQ(gl_request_reset(&r.c, GL_SRC_PANEL, r.now), GL_ERR_FAULT);
    /* pressing again with A still welded: still no way out */
    inputs(&r, r.in & ~GL_IN_ESTOP_B_OK);
    r.now += GL_MS(10);
    inputs(&r, r.in | GL_IN_ESTOP_B_OK);
    CHECK_EQ(gl_ack_fault(&r.c, r.now), GL_ERR_NOT_READY);
    CHECK(!(r.c.outputs & GL_OUT_POWER));
    /* weld repaired: a full press and release clears it */
    inputs(&r, r.in & ~(GL_IN_ESTOP_A_OK | GL_IN_ESTOP_B_OK));
    r.now += GL_MS(10);
    inputs(&r, r.in | GL_IN_ESTOP_A_OK | GL_IN_ESTOP_B_OK);
    CHECK_EQ(gl_ack_fault(&r.c, r.now), GL_OK);
}

int main(void)
{
    RUN(estop_both_channels_no_fault);
    RUN(estop_channel_mismatch_faults);
    RUN(mismatch_at_power_up_faults);
    RUN(welded_channel_cannot_be_acked_away);
    RUN(door_open_stops);
    RUN(door_ignored_when_not_wired);
    RUN(reset_button_acts_on_release);
    RUN(reset_button_bounce_ignored);
    RUN(reset_button_stuck_ignored);
    RUN(reset_button_held_at_power_up_ignored);
    RUN(relay_that_never_pulls_in_faults);
    RUN(welded_relay_faults_after_stop);
    RUN(welded_relay_blocks_reset);
    RUN(category1_ramps_then_cuts_power);
    RUN(estop_cuts_a_category1_ramp_short);
    RUN(invariants_hold_under_random_events);
    TEST_MAIN_END();
}
