/*
 * Input thread for estopd.
 *
 * The DDK pattern for a device input is a dedicated high-priority thread
 * that blocks until the hardware event, handles it, and goes back to
 * waiting; the kernel schedules it like any other thread, at its priority.
 * Two ways in:
 *
 *  - Pulse mode (default, Pi 5 with rpi_gpio): rpi_gpio's own interrupt
 *    service thread does InterruptAttachEvent()/InterruptWait() on the GPIO
 *    bank's vector and delivers our registered pulse with MsgDeliverEvent().
 *    This thread blocks in MsgReceivePulse() on a private channel.
 *
 *  - IST mode (-I <vector>): this thread attaches to an interrupt vector
 *    itself with InterruptAttachEvent(SIGEV_INTR), so it is the IST: it
 *    blocks in InterruptWait(), re-reads the lines, and unmasks. Used when
 *    the inputs sit on a controller whose interrupt we may share (several
 *    ISTs may attach to one vector). Not yet tested on hardware.
 *
 * Either way the lines are re-read in full on every wake-up, so a burst of
 * edges collapses into one consistent sample, and the 10 ms watchdog tick
 * polls them too in case an edge is ever lost.
 *
 * Copyright 2026 guardline authors. MIT licence.
 */
#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <sys/neutrino.h>
#include <sys/trace.h>

#include "inputs.h"

static void *pulse_thread(void *arg)
{
    gl_inputs_t *in = arg;
    struct _pulse p;
    in->start_err = 0;
    sem_post(&in->started);
    for (;;) {
        if (MsgReceivePulse(in->chid, &p, sizeof p, NULL) == -1) {
            if (errno == EINTR)
                continue;
            perror("estopd: MsgReceivePulse");
            break;
        }
        if (p.code != GL_PULSE_GPIO)
            continue;
        in->edges++;
        TraceEvent(_NTO_TRACE_INSERTSUSEREVENT, _NTO_TRACE_USERFIRST + 10,
                   p.value.sival_int, 0);
        gld_inputs_changed(in->drv);
        in->after();
    }
    /* falling out of the loop leaves the poll in the watchdog tick as the
     * only input path; make that visible as a fault rather than hide it */
    gld_hw_error(in->drv);
    return NULL;
}

static void *ist_thread(void *arg)
{
    gl_inputs_t *in = arg;
    struct sigevent ev;
    SIGEV_INTR_INIT(&ev);
    int id = InterruptAttachEvent(in->irq, &ev, _NTO_INTR_FLAGS_END);
    /* tell gl_inputs_start() how it went; main must not drop the interrupt
     * ability (or go on as if inputs work) before this attach is done */
    in->start_err = id == -1 ? errno : 0;
    sem_post(&in->started);
    if (id == -1) {
        perror("estopd: InterruptAttachEvent");
        gld_hw_error(in->drv);
        return NULL;
    }
    for (;;) {
        if (InterruptWait(0, NULL) == -1) {
            if (errno == EINTR)
                continue;
            perror("estopd: InterruptWait");
            break;
        }
        in->edges++;
        TraceEvent(_NTO_TRACE_INSERTSUSEREVENT, _NTO_TRACE_USERFIRST + 11, in->irq, 0);
        /* Unmask first. We never touch the controller's registers (the GPIO
         * server owns them and clears the cause), so there is nothing to
         * acknowledge here, and a vector shared with rpi_gpio's own IST must
         * not stay masked while we wait on rpi_gpio to read the lines. */
        InterruptUnmask(in->irq, id);
        gld_inputs_changed(in->drv);
        in->after();
    }
    InterruptDetach(id);
    gld_hw_error(in->drv);
    return NULL;
}

int gl_inputs_start(gl_inputs_t *in)
{
    in->chid = ChannelCreate(_NTO_CHF_PRIVATE);
    if (in->chid == -1)
        return errno;
    in->coid = ConnectAttach(0, 0, in->chid, _NTO_SIDE_CHANNEL, 0);
    if (in->coid == -1)
        return errno;

    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
    struct sched_param sp = {.sched_priority = in->prio};
    pthread_attr_setschedparam(&attr, &sp);
    pthread_t tid;
    sem_init(&in->started, 0, 0);
    int rc = pthread_create(&tid, &attr, in->irq >= 0 ? ist_thread : pulse_thread, in);
    pthread_attr_destroy(&attr);
    if (rc != EOK)
        return rc;
    /* wait until the thread is running (and, in IST mode, attached) */
    while (sem_wait(&in->started) == -1 && errno == EINTR)
        ;
    return in->start_err;
}
