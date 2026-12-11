/*
 * Client side of /dev/estop. On QNX each call is one devctl() on an open
 * descriptor; on the host the same calls go over the adapter's socket.
 * Every function returns 0 or a positive errno value.
 */
#ifndef GL_CLIENT_H
#define GL_CLIENT_H

#include "guardline/estop.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct gl_client gl_client_t;

/* path NULL = default (/dev/estop on QNX, <rundir>/estop.sock on host) */
int  glc_open(const char *path, gl_client_t **out);
void glc_close(gl_client_t *c);

int glc_claim(gl_client_t *c, const char *name, gl_claim_reply_t *r);
int glc_permit(gl_client_t *c, const gl_permit_t *p, gl_permit_reply_t *r);
int glc_status(gl_client_t *c, gl_status_t *s);
int glc_reset(gl_client_t *c, uint32_t source);
int glc_ack(gl_client_t *c);
int glc_stop(gl_client_t *c);

/* What a refused reset/ack means, in words for an operator. */
const char *glc_explain(int err);

#ifdef __cplusplus
}
#endif
#endif
