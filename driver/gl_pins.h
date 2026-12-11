/*
 * Which GPIO carries which signal, and what its electrical level means.
 *
 * Wiring convention (fail-safe, the usual one for safety inputs):
 *  - the e-stop has two ANTIVALENT channels, so the two pins sit at
 *    opposite levels when healthy:
 *      channel A: normally-closed contact to 0 V, pulled up. Healthy LOW;
 *                 pressed or cut wire reads HIGH.
 *      channel B: normally-open contact to 0 V, pulled up. Healthy HIGH;
 *                 pressed reads LOW.
 *    A short of both wires to 0 V makes A look healthy and B look pressed:
 *    the channels disagree and the driver faults after the discrepancy
 *    window. (A cut wire on B is only caught at the next press, when B
 *    fails to follow A; the driver then faults the same way.)
 *  - the door switch is a normally-closed contact to 0 V, pulled up:
 *    healthy LOW, open door or cut wire HIGH.
 *  - reset is a normally-open button to 0 V: pressed = LOW.
 *  - relay feedback is the series chain of K1 and K2 normally-closed
 *    auxiliary contacts to 0 V: both relays released = LOW.
 *  - K1 and K2 coils are driven HIGH = energised = power permitted. The
 *    coil supply passes through a retriggerable monostable fed by the
 *    watchdog pin, so the relays hold only while estopd keeps toggling it.
 */
#ifndef GL_PINS_H
#define GL_PINS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int k1, k2;       /* outputs: safety relay coils          */
    int stopreq;      /* output: controlled-stop request      */
    int wdog;         /* output: dynamic watchdog toggle      */
    int estop_a;      /* inputs */
    int estop_b;
    int door;         /* -1 if not wired */
    int reset;
    int fb;           /* -1 if not wired */
} gl_pins_t;

void gl_pins_defaults(gl_pins_t *p);
/* "k1=17,k2=27,estop_a=5" style overrides. Returns 0, or -1 on a bad spec. */
int  gl_pins_parse(gl_pins_t *p, const char *spec);
/* Returns 0 if no pin is used twice and all are in 0..27 (or -1 where allowed). */
int  gl_pins_check(const gl_pins_t *p);

/* Electrical level of each e-stop channel for a pressed/released button. */
static inline uint32_t gl_estop_a_level(int pressed) { return pressed ? 1u : 0u; }
static inline uint32_t gl_estop_b_level(int pressed) { return pressed ? 0u : 1u; }

/* Translate electrical levels to GL_IN_* meaning; level(pin) returns 0/1. */
typedef int (*gl_level_fn)(void *ctx, int pin, uint32_t *level);
int gl_pins_read(const gl_pins_t *p, gl_level_fn level, void *ctx, uint32_t *inputs);

#ifdef __cplusplus
}
#endif
#endif
