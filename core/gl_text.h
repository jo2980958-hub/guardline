#ifndef GL_TEXT_H
#define GL_TEXT_H

#include "guardline/estop.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Human-readable status, as printed by `cat /dev/estop`. Returns the length
 * that would have been written (snprintf convention). */
int gl_format_status(const gl_status_t *s, char *buf, unsigned len);

enum { GL_TEXT_BAD = 0, GL_TEXT_RESET, GL_TEXT_ACK, GL_TEXT_STOP };
/* One word: "reset", "ack" or "stop", optional trailing newline. */
int gl_parse_command(const char *text, unsigned len);

#ifdef __cplusplus
}
#endif
#endif
