/* Host build of the client: the adapter's SOCK_SEQPACKET socket.
 * Copyright 2026 guardline authors. MIT licence. */
#define _GNU_SOURCE
#include "gl_client.h"
#include "gl_wire.h"
#include "gl_simgpio.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

struct gl_client {
    int fd;
    gl_wire_req_t rq;
    gl_wire_rep_t rp;
};

int glc_open(const char *path, gl_client_t **out)
{
    gl_client_t *c = calloc(1, sizeof *c);
    if (!c) return ENOMEM;
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    if (path)
        snprintf(a.sun_path, sizeof a.sun_path, "%s", path);
    else
        snprintf(a.sun_path, sizeof a.sun_path, "%s/estop.sock", gl_sim_rundir());
    c->fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if (c->fd < 0 || connect(c->fd, (struct sockaddr *)&a, sizeof a) != 0) {
        int e = errno == ECONNREFUSED ? ENOENT : errno;
        if (c->fd >= 0) close(c->fd);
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

static int call(gl_client_t *c, uint32_t cmd, const void *in, size_t inlen,
                void *out, size_t outlen)
{
    c->rq.cmd = cmd;
    c->rq.len = (uint32_t)inlen;
    if (inlen) memcpy(c->rq.data, in, inlen);
    if (send(c->fd, &c->rq, GL_WIRE_HDR + inlen, MSG_NOSIGNAL) < 0)
        return errno;
    ssize_t n = recv(c->fd, &c->rp, sizeof c->rp, 0);
    if (n < 0) return errno;
    if (n < (ssize_t)GL_WIRE_HDR) return EPIPE;
    if (c->rp.err) return c->rp.err;
    if (out) {
        if (c->rp.len < outlen) return EBADMSG;
        memcpy(out, c->rp.data, outlen);
    }
    return 0;
}

int glc_claim(gl_client_t *c, const char *name, gl_claim_reply_t *r)
{
    gl_claim_t m = {GL_PROTO_VERSION, (uint32_t)getpid(), {0}};
    snprintf(m.name, sizeof m.name, "%s", name ? name : "");
    return call(c, GL_CMD_CLAIM, &m, sizeof m, r, sizeof *r);
}

int glc_permit(gl_client_t *c, const gl_permit_t *p, gl_permit_reply_t *r)
{
    return call(c, GL_CMD_PERMIT, p, sizeof *p, r, sizeof *r);
}

int glc_status(gl_client_t *c, gl_status_t *s)
{
    return call(c, GL_CMD_STATUS, NULL, 0, s, sizeof *s);
}

int glc_reset(gl_client_t *c, uint32_t source)
{
    gl_request_t r = {source, 0};
    return call(c, GL_CMD_RESET, &r, sizeof r, NULL, 0);
}

int glc_ack(gl_client_t *c)
{
    gl_request_t r = {GL_SRC_CLI, 0};
    return call(c, GL_CMD_ACKFAULT, &r, sizeof r, NULL, 0);
}

int glc_stop(gl_client_t *c)
{
    gl_request_t r = {GL_SRC_CLI, 0};
    return call(c, GL_CMD_STOP, &r, sizeof r, NULL, 0);
}
