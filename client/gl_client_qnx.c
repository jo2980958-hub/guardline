/*
 * QNX build of the client: plain POSIX open() + devctl() on /dev/estop.
 * The kernel carries each devctl() as one synchronous message to estopd,
 * and estopd writes the stop line before it replies.
 *
 * Copyright 2026 guardline authors. MIT licence.
 */
#include "gl_client.h"

#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct gl_client {
    int fd;
};

int glc_open(const char *path, gl_client_t **out)
{
    gl_client_t *c = calloc(1, sizeof *c);
    if (!c) return ENOMEM;
    c->fd = open(path ? path : GL_DEVICE_PATH, O_RDWR | O_CLOEXEC);
    if (c->fd < 0) {
        int e = errno;
        free(c);
        return e;
    }
    *out = c;
    return 0;
}

void glc_close(gl_client_t *c)
{
    if (!c) return;
    close(c->fd);
    free(c);
}

int glc_claim(gl_client_t *c, const char *name, gl_claim_reply_t *r)
{
    gl_claim_io_t io;
    memset(&io, 0, sizeof io);
    io.in.proto_version = GL_PROTO_VERSION;
    io.in.pid = (uint32_t)getpid();
    snprintf(io.in.name, sizeof io.in.name, "%s", name ? name : "");
    int rc = devctl(c->fd, DCMD_ESTOP_CLAIM, &io, sizeof io, NULL);
    if (rc == 0 && r) *r = io.out;
    return rc;
}

int glc_permit(gl_client_t *c, const gl_permit_t *p, gl_permit_reply_t *r)
{
    gl_permit_io_t io;
    io.in = *p;
    int rc = devctl(c->fd, DCMD_ESTOP_PERMIT, &io, sizeof io, NULL);
    if (rc == 0 && r) *r = io.out;
    return rc;
}

int glc_status(gl_client_t *c, gl_status_t *s)
{
    return devctl(c->fd, DCMD_ESTOP_STATUS, s, sizeof *s, NULL);
}

int glc_reset(gl_client_t *c, uint32_t source)
{
    gl_request_t r = {source, 0};
    return devctl(c->fd, DCMD_ESTOP_RESET, &r, sizeof r, NULL);
}

int glc_ack(gl_client_t *c)
{
    gl_request_t r = {GL_SRC_CLI, 0};
    return devctl(c->fd, DCMD_ESTOP_ACKFAULT, &r, sizeof r, NULL);
}

int glc_stop(gl_client_t *c)
{
    gl_request_t r = {GL_SRC_CLI, 0};
    return devctl(c->fd, DCMD_ESTOP_STOP, &r, sizeof r, NULL);
}
