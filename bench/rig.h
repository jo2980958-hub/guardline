/* Host rig: plantsim + estopd_host in a private run directory. */
#ifndef GL_RIG_H
#define GL_RIG_H

#include <sys/types.h>
#include "gl_channel.h"
#include "gl_pins.h"
#include "gl_simgpio.h"

typedef struct {
    pid_t plant, estopd;
    char dir[64];
    gl_simgpio_t *g;
    gl_pins_t pins;
    const char *const *estopd_args;
} rig_t;

/* extra: NULL-terminated estopd_host arguments (may be NULL) */
int  rig_start(rig_t *r, const char *const *extra);
int  rig_start_estopd(rig_t *r);
void rig_kill_estopd(rig_t *r);
void rig_stop(rig_t *r);
int  rig_wait_state(gl_client_t *c, uint32_t state, int timeout_ms);
void rig_press(rig_t *r, int pin, int level); /* sets level + raises the irq */
void rig_sleep_ms(unsigned ms);
/* Bring a fresh rig to RUN with ch claimed; sends permits as it goes. */
int  rig_bring_up(rig_t *r, gl_channel_t *ch, gl_client_t *ctl);

#endif
