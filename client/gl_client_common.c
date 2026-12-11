/* Shared by both client builds. Copyright 2026 guardline authors. MIT licence. */
#include "gl_client.h"

#include <errno.h>
#include <string.h>

const char *glc_explain(int err)
{
    switch (err) {
    case 0: return "done";
    case EAGAIN: return "a stop cause is still present";
    case EPERM: return "a fault is latched: acknowledge it first";
    case EALREADY: return "nothing to do in this state";
    case EBUSY: return "another vision process owns the channel";
    case ENOTCONN: return "no vision channel";
    case EACCES: return "this process is not allowed to do that";
    case ENOENT: return "estopd is not running";
    default: return strerror(err);
    }
}
