/*
 * estopd I/O handlers: `cat /dev/estop` (read), `echo reset|ack|stop >
 * /dev/estop` (write), and the devctl() commands of include/guardline/estop.h.
 *
 * Copyright 2026 guardline authors. MIT licence.
 */
#include "estopd_priv.h"

#include <errno.h>
#include <string.h>
#include <devctl.h>
#include <sys/neutrino.h>

#include "estopd_setup.h"
#include "gl_text.h"

/* ---- read and write ------------------------------------------------------ */

int estopd_io_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb)
{
    int st = iofunc_read_verify(ctp, msg, &ocb->hdr, NULL);
    if (st != EOK)
        return st;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE)
        return ENOSYS;
    if (ocb->hdr.offset == 0) {
        gl_status_t s;
        gld_status(&drv, &s);
        int n = gl_format_status(&s, ocb->text, sizeof ocb->text);
        ocb->text_len = n < (int)sizeof ocb->text ? n : (int)sizeof ocb->text - 1;
    }
    size_t want = _IO_READ_GET_NBYTES(msg);
    off_t left = ocb->text_len - ocb->hdr.offset;
    size_t n = left > 0 ? ((size_t)left < want ? (size_t)left : want) : 0;
    _IO_SET_READ_NBYTES(ctp, n);
    if (n == 0)
        return _RESMGR_NPARTS(0);
    SETIOV(ctp->iov, ocb->text + ocb->hdr.offset, n);
    ocb->hdr.offset += (off_t)n;
    ocb->hdr.attr->flags |= IOFUNC_ATTR_ATIME;
    return _RESMGR_NPARTS(1);
}

/* tools/build-ablation.sh only, never installed: GL_ABLATE_RESET_ABILITY drops
 * the guardline/reset check, so any client with write access may reset */
#ifndef GL_ABLATE_RESET_ABILITY
#define reset_allowed(ctp) estopd_client_has(ctp, able_reset)
#else
#define reset_allowed(ctp) ((void)(ctp), 1)
#endif

int estopd_io_write(resmgr_context_t *ctp, io_write_t *msg, RESMGR_OCB_T *ocb)
{
    int st = iofunc_write_verify(ctp, msg, &ocb->hdr, NULL);
    if (st != EOK)
        return st;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE)
        return ENOSYS;
    size_t n = _IO_WRITE_GET_NBYTES(msg);
    char buf[32];
    if (n == 0 || n >= sizeof buf)
        return EINVAL;
    if (resmgr_msgget(ctp, buf, n, sizeof msg->i) != (ssize_t)n)
        return EIO;
    int rc;
    switch (gl_parse_command(buf, (unsigned)n)) {
    case GL_TEXT_STOP:
        /* stopping is never gated on an ability */
        rc = gld_stop(&drv);
        if (rc == EALREADY)
            rc = EOK;
        break;
    case GL_TEXT_RESET:
        rc = reset_allowed(ctp) ? gld_reset(&drv, GL_SRC_CLI) : EACCES;
        break;
    case GL_TEXT_ACK:
        rc = reset_allowed(ctp) ? gld_ack(&drv) : EACCES;
        break;
    default:
        return EINVAL;
    }
    rearm();
    if (rc != EOK)
        return rc;
    _IO_SET_WRITE_NBYTES(ctp, n);
    return EOK;
}

static int reply_data(resmgr_context_t *ctp, io_devctl_t *msg, const void *d, size_t n)
{
    memset(&msg->o, 0, sizeof msg->o);
    msg->o.ret_val = 0;
    msg->o.nbytes = (uint32_t)n;
    memcpy(_DEVCTL_DATA(msg->o), d, n);
    return _RESMGR_PTR(ctp, &msg->o, sizeof msg->o + n);
}

int estopd_io_devctl(resmgr_context_t *ctp, io_devctl_t *msg, RESMGR_OCB_T *ocb)
{
    int st = iofunc_devctl_default(ctp, msg, &ocb->hdr);
    if (st != _RESMGR_DEFAULT)
        return st;

    /* everything we accept fits in the receive buffer; anything shorter
     * than its declared structure is rejected, not guessed at */
    size_t have = ctp->size > sizeof msg->i ? ctp->size - sizeof msg->i : 0;
    void *data = _DEVCTL_DATA(msg->i);
    int wr = (ocb->hdr.ioflag & _IO_FLAG_WR) != 0;
    int rc;

    switch (msg->i.dcmd) {
    case DCMD_ESTOP_STATUS: {
        gl_status_t s;
        gld_status(&drv, &s);
        return reply_data(ctp, msg, &s, sizeof s);
    }
    case DCMD_ESTOP_CLAIM: {
        if (have < sizeof(gl_claim_t))
            return EBADMSG;
        if (!wr)
            return EBADF;
        if (!estopd_client_has(ctp, able_vision))
            return EACCES;
        gl_claim_t c;
        memcpy(&c, data, sizeof c);
        c.name[sizeof c.name - 1] = 0;
        if (c.proto_version != GL_PROTO_VERSION)
            return EPROTO;
        gl_claim_reply_t r;
        /* the pid comes from the kernel, not from the message */
        rc = gld_claim(&drv, (uint32_t)ctp->info.pid, c.name, &r);
        if (rc != EOK)
            return rc;
        owner = ocb;
        owner_pid = (uint32_t)ctp->info.pid;
        rearm();
        if (slog)
            slog2f(slog, 0, SLOG2_INFO, "estopd: vision channel claimed by %s pid %d",
                   c.name, ctp->info.pid);
        return reply_data(ctp, msg, &r, sizeof r);
    }
    case DCMD_ESTOP_PERMIT: {
        if (have < sizeof(gl_permit_t))
            return EBADMSG;
        if (ocb != owner)
            return EPERM;
        gl_permit_t p;
        gl_permit_reply_t r;
        memcpy(&p, data, sizeof p);
        rc = gld_permit(&drv, &p, &r);
        rearm();
        if (rc != EOK)
            return rc;
        return reply_data(ctp, msg, &r, sizeof r);
    }
    case DCMD_ESTOP_RESET:
        if (!wr)
            return EBADF;
        if (!reset_allowed(ctp))
            return EACCES;
        {
            gl_request_t q = {GL_SRC_PANEL, 0};
            if (have >= sizeof q)
                memcpy(&q, data, sizeof q);
            rc = gld_reset(&drv, q.source);
        }
        rearm();
        return rc;
    case DCMD_ESTOP_ACKFAULT:
        if (!wr)
            return EBADF;
        if (!reset_allowed(ctp))
            return EACCES;
        rc = gld_ack(&drv);
        rearm();
        return rc;
    case DCMD_ESTOP_STOP:
        if (!wr)
            return EBADF;
        rc = gld_stop(&drv);
        rearm();
        return rc;
    default:
        return ENOSYS;
    }
}

