/*
 * The part of estopd that is the same on QNX and on the host: one safety
 * core, one set of lines, one lock, and the rule that the lines are written
 * before any client gets a reply.
 *
 * Front ends:
 *   driver/qnx/estopd.c        resource manager at /dev/estop (QNX)
 *   driver/host/estopd_host.c  Unix-socket adapter for host tests
 */
#ifndef GL_DRIVER_H
#define GL_DRIVER_H

#include <pthread.h>
#include <stdint.h>

#include "gl_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Hardware backend. Each call returns 0 or an errno value. */
typedef struct {
    const char *name;
    /* Drive the logical outputs (GL_OUT_*). Must drop POWER before
     * touching anything else when POWER goes off. */
    int (*write_outputs)(void *ctx, uint32_t outputs);
    /* Read all inputs, already translated to GL_IN_* meaning. */
    int (*read_inputs)(void *ctx, uint32_t *inputs);
    /* Toggle the dynamic watchdog line. Hardware holds the relays only
     * while this keeps toggling, so a hung or dead driver drops them. */
    int (*kick)(void *ctx);
} gl_hw_ops_t;

/* Trace points; on QNX these become TraceEvent() user events. */
enum {
    GL_TR_PERMIT = 1,  /* a: seq, b: flags              */
    GL_TR_LINE = 2,    /* a: outputs written, b: state  */
    GL_TR_STATE = 3,   /* a: state, b: latched cause    */
    GL_TR_INPUTS = 4,  /* a: inputs, b: 0               */
    GL_TR_DEADLINE = 5 /* a: state, b: 0                */
};
typedef void (*gl_trace_fn)(int event, uint32_t a, uint32_t b);

typedef struct {
    pthread_mutex_t lock;
    gl_core_t core;
    const gl_hw_ops_t *hw;
    void *hw_ctx;
    gl_trace_fn trace;
    uint32_t applied;      /* outputs last written successfully          */
    int applied_valid;
    uint32_t last_state;
    uint64_t power_off_ns; /* time of the last POWER on->off write       */
    uint32_t kick_level;
} gl_drv_t;

uint64_t gl_now_ns(void);

int  gld_init(gl_drv_t *d, const gl_config_t *cfg, const gl_hw_ops_t *hw,
              void *hw_ctx, gl_trace_fn trace);

/* Each of these takes the lock, runs the core, writes the lines, and only
 * then returns. Return values are 0 or an errno value for the client. */
void gld_inputs_changed(gl_drv_t *d);
void gld_hw_error(gl_drv_t *d);
void gld_timer(gl_drv_t *d);
void gld_kick(gl_drv_t *d);
int  gld_claim(gl_drv_t *d, uint32_t pid, const char *name, gl_claim_reply_t *r);
void gld_release(gl_drv_t *d, uint32_t pid);
int  gld_permit(gl_drv_t *d, const gl_permit_t *p, gl_permit_reply_t *r);
int  gld_reset(gl_drv_t *d, uint32_t source);
int  gld_ack(gl_drv_t *d);
int  gld_stop(gl_drv_t *d);
void gld_status(gl_drv_t *d, gl_status_t *s);
uint64_t gld_next_deadline(gl_drv_t *d);
int  gld_errno(int core_rc);

#ifdef __cplusplus
}
#endif
#endif
