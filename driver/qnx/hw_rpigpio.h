/* GPIO backend over the rpi_gpio message protocol. */
#ifndef GL_HW_RPIGPIO_H
#define GL_HW_RPIGPIO_H

#include <sys/siginfo.h>
#include "gl_driver.h"
#include "gl_pins.h"

typedef struct {
    int fd;            /* /dev/gpio/msg */
    gl_pins_t pins;
    unsigned wdog_level;
    struct sigevent ev; /* registered, updateable edge pulse */
} rpigpio_t;

extern const gl_hw_ops_t rpigpio_ops;

/* Open the GPIO server and put every pin in its safe configuration:
 * outputs LOW (relays released), inputs with pull-ups. Returns 0/errno. */
int rpigpio_open(rpigpio_t *h, const char *path, const gl_pins_t *pins);
/* Ask the GPIO server to send a pulse (code, priority) on coid for every
 * edge on every input pin. Returns 0/errno. */
int rpigpio_watch(rpigpio_t *h, int coid, int prio, int code);

#endif
