/*
 * End-to-end on the host adapter: real processes (plantsim, estopd_host,
 * this test as the vision client and operator), real sockets and timers.
 * Each scenario checks the relays as plantsim sees them, not just the
 * driver's own opinion.
 */
#define _GNU_SOURCE
#include "gl_test.h"
#include "rig.h"

#include <errno.h>
#include <signal.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define CLEAR (GL_PERMIT_ZONE_CLEAR | GL_PERMIT_VIEW_OK)

static rig_t R;
static gl_client_t *ctl;

static int relays(void) { return (int)atomic_load(&R.g->relay_energised); }

static int wait_relays(int want, int timeout_ms)
{
    for (int t = 0; t <= timeout_ms; t++) {
        if (relays() == want) return 0;
        rig_sleep_ms(1);
    }
    return -1;
}

static void finish(void);

static void start(const char *const *args)
{
    if (R.plant > 0) /* a failed CHECK left the last rig running */
        finish();
    if (rig_start(&R, args) != 0) {
        fprintf(stderr, "rig did not start\n");
        exit(1);
    }
    if (glc_open(NULL, &ctl) != 0) {
        fprintf(stderr, "cannot open estopd\n");
        exit(1);
    }
}

static void finish(void)
{
    if (ctl)
        glc_close(ctl);
    ctl = 0;
    rig_stop(&R);
}

static void comes_up_stopped_and_runs_after_reset(void)
{
    start(NULL);
    gl_status_t s;
    CHECK_EQ(glc_status(ctl, &s), 0);
    CHECK_EQ(s.state, GL_STATE_STOPPED);
    CHECK_EQ(s.latched, GL_CAUSE_POWER_UP);
    CHECK_EQ(relays(), 0);
    CHECK_EQ(glc_reset(ctl, GL_SRC_CLI), EAGAIN); /* no vision yet */
    gl_channel_t ch;
    CHECK_EQ(glch_open(&ch, NULL, "test"), 0);
    CHECK_EQ(rig_bring_up(&R, &ch, ctl), 0);
    CHECK_EQ(wait_relays(1, 200), 0);
    CHECK_EQ(glc_status(ctl, &s), 0);
    CHECK_EQ(s.state, GL_STATE_RUN);
    glch_close(&ch);
    finish();
}

static void person_in_zone_drops_relays(void)
{
    start(NULL);
    gl_channel_t ch;
    CHECK_EQ(glch_open(&ch, NULL, "test"), 0);
    CHECK_EQ(rig_bring_up(&R, &ch, ctl), 0);
    CHECK_EQ(wait_relays(1, 200), 0);
    uint64_t t = glch_now();
    CHECK_EQ(glch_send(&ch, GL_PERMIT_VIEW_OK, 1, 0, t, t), 0);
    /* the reply comes after the line write */
    CHECK_EQ(ch.last.state, GL_STATE_STOPPED);
    CHECK_EQ(atomic_load(&R.g->level[R.pins.k1]), 0);
    CHECK_EQ(wait_relays(0, 50), 0);
    /* walking out does not restart the machine */
    for (int i = 0; i < 5; i++) {
        uint64_t n = glch_now();
        glch_send(&ch, CLEAR, 0, 0, n, n);
        rig_sleep_ms(20);
    }
    CHECK_EQ(relays(), 0);
    CHECK_EQ(glc_reset(ctl, GL_SRC_CLI), 0);
    CHECK_EQ(wait_relays(1, 100), 0);
    glch_close(&ch);
    finish();
}

static void silent_vision_stops_at_deadline(void)
{
    start(NULL);
    gl_channel_t ch;
    CHECK_EQ(glch_open(&ch, NULL, "test"), 0);
    CHECK_EQ(rig_bring_up(&R, &ch, ctl), 0);
    uint64_t t = glch_now();
    glch_send(&ch, CLEAR, 0, 0, t, t);
    uint64_t last = glch_now();
    CHECK_EQ(wait_relays(0, 400), 0);
    uint64_t drop = atomic_load(&R.g->changed_ns[R.pins.k1]);
    double ms = (double)(drop - last) / 1e6;
    CHECK(ms >= 199.0 && ms < 260.0);
    gl_status_t s;
    glc_status(ctl, &s);
    CHECK_EQ(s.latched, GL_CAUSE_HEARTBEAT_LATE);
    glch_close(&ch);
    finish();
}

static void vision_child(void)
{
    gl_channel_t ch;
    if (glch_open(&ch, NULL, "child")) _exit(1);
    for (;;) {
        uint64_t t = glch_now();
        glch_send(&ch, CLEAR, 0, 0, t, t);
        rig_sleep_ms(40);
    }
}

static void killed_vision_stops_without_waiting(void)
{
    start(NULL);
    pid_t child = fork();
    if (child == 0) vision_child();
    gl_status_t s;
    for (int i = 0; i < 200; i++) {
        if (glc_status(ctl, &s) == 0 && s.channel_owner == (uint32_t)child && s.permits_ok >= 4)
            break;
        rig_sleep_ms(5);
    }
    CHECK_EQ(glc_reset(ctl, GL_SRC_CLI), 0);
    CHECK_EQ(wait_relays(1, 200), 0);
    rig_sleep_ms(30);
    uint64_t t = glch_now();
    kill(child, SIGKILL);
    waitpid(child, NULL, 0);
    CHECK_EQ(wait_relays(0, 100), 0);
    double ms = (double)(atomic_load(&R.g->changed_ns[R.pins.k1]) - t) / 1e6;
    CHECK(ms < 50.0); /* far inside the 200 ms heartbeat: the close did it */
    glc_status(ctl, &s);
    CHECK_EQ(s.latched, GL_CAUSE_CHANNEL_CLOSED);
    finish();
}

static void killed_driver_drops_relays_by_watchdog(void)
{
    start(NULL);
    gl_channel_t ch;
    CHECK_EQ(glch_open(&ch, NULL, "test"), 0);
    CHECK_EQ(rig_bring_up(&R, &ch, ctl), 0);
    CHECK_EQ(wait_relays(1, 200), 0);
    uint64_t t = glch_now();
    rig_kill_estopd(&R);
    /* nobody wrote the coil lines low: they are still HIGH */
    CHECK_EQ(atomic_load(&R.g->level[R.pins.k1]), 1);
    CHECK_EQ(wait_relays(0, 200), 0);
    CHECK_EQ(atomic_load(&R.g->relay_off_reason), 2); /* watchdog */
    double ms = (double)(atomic_load(&R.g->relay_off_ns) - t) / 1e6;
    CHECK(ms <= 60.0);
    /* a restarted driver comes back stopped */
    glch_close(&ch);
    CHECK_EQ(rig_start_estopd(&R), 0);
    glc_close(ctl);
    CHECK_EQ(glc_open(NULL, &ctl), 0);
    gl_status_t s;
    CHECK_EQ(glc_status(ctl, &s), 0);
    CHECK_EQ(s.state, GL_STATE_STOPPED);
    CHECK_EQ(s.latched, GL_CAUSE_POWER_UP);
    CHECK_EQ(atomic_load(&R.g->level[R.pins.k1]), 0);
    finish();
}

static void estop_and_mismatch_and_door(void)
{
    start(NULL);
    gl_channel_t ch;
    CHECK_EQ(glch_open(&ch, NULL, "test"), 0);
    CHECK_EQ(rig_bring_up(&R, &ch, ctl), 0);
    CHECK_EQ(wait_relays(1, 200), 0);
    /* both channels: a stop, no fault */
    rig_press(&R, R.pins.estop_a, (int)gl_estop_a_level(1));
    rig_press(&R, R.pins.estop_b, (int)gl_estop_b_level(1));
    CHECK_EQ(wait_relays(0, 50), 0);
    gl_status_t s;
    glc_status(ctl, &s);
    CHECK_EQ(s.state, GL_STATE_STOPPED);
    CHECK_EQ(s.latched, GL_CAUSE_ESTOP_PRESSED);
    CHECK_EQ(glc_reset(ctl, GL_SRC_CLI), EAGAIN);
    rig_press(&R, R.pins.estop_a, (int)gl_estop_a_level(0));
    rig_press(&R, R.pins.estop_b, (int)gl_estop_b_level(0));
    rig_sleep_ms(80);
    for (int i = 0; i < 4; i++) {
        uint64_t t = glch_now();
        glch_send(&ch, CLEAR, 0, 0, t, t);
        rig_sleep_ms(20);
    }
    CHECK_EQ(glc_reset(ctl, GL_SRC_CLI), 0);
    CHECK_EQ(wait_relays(1, 100), 0);
    /* one channel only: a stop at once, then a fault after 50 ms */
    rig_press(&R, R.pins.estop_b, (int)gl_estop_b_level(1));
    CHECK_EQ(wait_relays(0, 50), 0);
    rig_sleep_ms(90);
    glc_status(ctl, &s);
    CHECK_EQ(s.state, GL_STATE_FAULT);
    CHECK_EQ(s.latched, GL_CAUSE_ESTOP_MISMATCH);
    CHECK_EQ(glc_reset(ctl, GL_SRC_CLI), EPERM);
    CHECK_EQ(glc_ack(ctl), EAGAIN); /* still disagreeing */
    rig_press(&R, R.pins.estop_b, (int)gl_estop_b_level(0));
    rig_sleep_ms(20);
    CHECK_EQ(glc_ack(ctl), EAGAIN); /* agreeing again is not enough */
    /* a full press and release that both channels follow */
    rig_press(&R, R.pins.estop_a, (int)gl_estop_a_level(1));
    rig_press(&R, R.pins.estop_b, (int)gl_estop_b_level(1));
    rig_sleep_ms(20);
    rig_press(&R, R.pins.estop_a, (int)gl_estop_a_level(0));
    rig_press(&R, R.pins.estop_b, (int)gl_estop_b_level(0));
    rig_sleep_ms(20);
    CHECK_EQ(glc_ack(ctl), 0);
    for (int i = 0; i < 4; i++) {
        uint64_t t = glch_now();
        glch_send(&ch, CLEAR, 0, 0, t, t);
        rig_sleep_ms(20);
    }
    /* the reset button, held and released */
    rig_press(&R, R.pins.reset, 0);
    rig_sleep_ms(150);
    uint64_t t = glch_now();
    glch_send(&ch, CLEAR, 0, 0, t, t);
    rig_press(&R, R.pins.reset, 1);
    CHECK_EQ(wait_relays(1, 100), 0);
    /* the door */
    rig_press(&R, R.pins.door, 1);
    CHECK_EQ(wait_relays(0, 50), 0);
    glc_status(ctl, &s);
    CHECK_EQ(s.latched, GL_CAUSE_DOOR_OPEN);
    glch_close(&ch);
    finish();
}

static void second_vision_client_refused(void)
{
    start(NULL);
    gl_channel_t a, b;
    CHECK_EQ(glch_open(&a, NULL, "first"), 0);
    CHECK_EQ(glch_open(&b, NULL, "second"), EBUSY);
    glch_close(&a);
    finish();
}

/* both e-stop wires shorted to 0 V: with antivalent channels A reads
 * healthy and B reads pressed, so it stops at once and faults */
static void estop_wires_shorted_to_ground_fault(void)
{
    start(NULL);
    gl_channel_t ch;
    CHECK_EQ(glch_open(&ch, NULL, "test"), 0);
    CHECK_EQ(rig_bring_up(&R, &ch, ctl), 0);
    CHECK_EQ(wait_relays(1, 200), 0);
    rig_press(&R, R.pins.estop_a, 0);
    rig_press(&R, R.pins.estop_b, 0);
    CHECK_EQ(wait_relays(0, 50), 0);
    rig_sleep_ms(90);
    gl_status_t s;
    glc_status(ctl, &s);
    CHECK_EQ(s.state, GL_STATE_FAULT);
    CHECK_EQ(s.latched, GL_CAUSE_ESTOP_MISMATCH); /* a fault outranks the stop before it */
    CHECK(s.active & GL_CAUSE_ESTOP_PRESSED);
    CHECK_EQ(glc_ack(ctl), EAGAIN);
    glch_close(&ch);
    finish();
}

int main(void)
{
    signal(SIGPIPE, SIG_IGN);
    RUN(comes_up_stopped_and_runs_after_reset);
    RUN(person_in_zone_drops_relays);
    RUN(silent_vision_stops_at_deadline);
    RUN(killed_vision_stops_without_waiting);
    RUN(killed_driver_drops_relays_by_watchdog);
    RUN(estop_and_mismatch_and_door);
    RUN(estop_wires_shorted_to_ground_fault);
    RUN(second_vision_client_refused);
    if (R.plant > 0)
        finish();
    TEST_MAIN_END();
}
