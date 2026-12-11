/* State shared between estopd's source files. Include before any other
 * iofunc header: it overrides the OCB type. */
#ifndef ESTOPD_PRIV_H
#define ESTOPD_PRIV_H

#include <stdint.h>

struct estop_ocb;
#define IOFUNC_OCB_T struct estop_ocb
#define RESMGR_OCB_T struct estop_ocb
#include <sys/iofunc.h>
#include <sys/slog2.h>

#include "gl_driver.h"

#define TEXT_MAX 2048

struct estop_ocb {
    iofunc_ocb_t hdr; /* must be first */
    int text_len;     /* snapshot taken when a read starts at offset 0 */
    char text[TEXT_MAX];
};

extern gl_drv_t drv;
extern struct estop_ocb *owner; /* the OCB that holds the vision channel */
extern uint32_t owner_pid;
extern int able_vision, able_reset;
extern slog2_buffer_t slog;
void rearm(void); /* re-arm the deadline timer from the core's next deadline */

int estopd_io_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb);
int estopd_io_write(resmgr_context_t *ctp, io_write_t *msg, RESMGR_OCB_T *ocb);
int estopd_io_devctl(resmgr_context_t *ctp, io_devctl_t *msg, RESMGR_OCB_T *ocb);

#endif
