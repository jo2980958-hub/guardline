/*
 * Host adapter framing: the devctl() commands of /dev/estop carried over a
 * Unix SOCK_SEQPACKET socket, one request and one reply per packet. QNX
 * builds do not use this file; they call devctl() on /dev/estop.
 */
#ifndef GL_WIRE_H
#define GL_WIRE_H

#include <stdint.h>

#define GL_WIRE_MAX 1024

typedef struct {
    uint32_t cmd; /* GL_CMD_* */
    uint32_t len;
    uint8_t data[GL_WIRE_MAX];
} gl_wire_req_t;

typedef struct {
    int32_t err; /* 0 or an errno value */
    uint32_t len;
    uint8_t data[GL_WIRE_MAX];
} gl_wire_rep_t;

#define GL_WIRE_HDR 8u

#endif
