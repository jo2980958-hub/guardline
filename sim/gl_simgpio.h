/*
 * Host-only simulated GPIO bank: a shared-memory page that stands in for
 * the pins, the relays and the watchdog monostable, so the whole system
 * can run and be measured on a Linux machine. Not built for QNX; on QNX
 * the equivalent is gpiosim (a resource manager speaking rpi_gpio's
 * message protocol), or the real rpi_gpio on a Pi 5.
 */
#ifndef GL_SIMGPIO_H
#define GL_SIMGPIO_H

#include <stdatomic.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GL_SIM_MAGIC 0x474C5347u /* "GLSG" */
#define GL_SIM_PINS 28

typedef struct {
    uint32_t magic;
    uint32_t version;
    _Atomic uint32_t level[GL_SIM_PINS];      /* electrical level 0/1      */
    _Atomic uint64_t changed_ns[GL_SIM_PINS]; /* CLOCK_MONOTONIC           */
    _Atomic uint64_t kick_ns;                 /* last watchdog toggle      */
    _Atomic uint32_t kick_count;
    /* written by plantsim, the relay + monostable model */
    _Atomic uint32_t relay_energised;
    _Atomic uint64_t relay_on_ns;
    _Atomic uint64_t relay_off_ns;
    _Atomic uint32_t relay_off_reason; /* 1 = coil command, 2 = watchdog */
} gl_simgpio_t;

/* Directory for sockets and the shared page; $GUARDLINE_RUN or /tmp/guardline-<uid>. */
const char *gl_sim_rundir(void);
/* Map the bank. create=1 makes and initialises it (healthy inputs). */
gl_simgpio_t *gl_sim_map(int create);
void gl_sim_set(gl_simgpio_t *g, int pin, uint32_t level);
/* Tell estopd an input edge happened: the simulated interrupt line. */
void gl_sim_irq(void);
uint64_t gl_sim_now(void);

#ifdef __cplusplus
}
#endif
#endif
