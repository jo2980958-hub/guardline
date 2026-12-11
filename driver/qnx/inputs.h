/* The input thread: the second stage of interrupt handling for the
 * e-stop, door, reset and relay-feedback lines. */
#ifndef GL_INPUTS_H
#define GL_INPUTS_H

#include <semaphore.h>

#include "gl_driver.h"

#define GL_PULSE_GPIO (_PULSE_CODE_MINAVAIL + 1)

typedef struct {
    gl_drv_t *drv;
    void (*after)(void); /* re-arm the deadline timer */
    int prio;            /* SCHED_FIFO priority of the thread */
    int irq;             /* -1: edges arrive as pulses from the GPIO server
                            >=0: attach to this interrupt vector ourselves */
    int chid, coid;      /* private channel for edge pulses */
    volatile unsigned edges;
    sem_t started;       /* posted by the thread once it is ready */
    int start_err;       /* 0, or why the thread could not start */
} gl_inputs_t;

/* Create the channel (so the GPIO server can be told where to send
 * pulses) and start the thread. Returns 0 or errno. */
int gl_inputs_start(gl_inputs_t *in);

#endif
