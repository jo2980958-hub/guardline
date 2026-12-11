/* Helpers shared by the core's own source files; not part of the API. */
#ifndef GL_CORE_INTERNAL_H
#define GL_CORE_INTERNAL_H

#include "gl_core.h"

void gli_set_state(gl_core_t *c, uint32_t s, uint64_t now);
void gli_set_outputs(gl_core_t *c, uint32_t out, uint64_t now);
/* begin a stop for cause with stop category cat (0 or 1) */
void gli_stop(gl_core_t *c, uint32_t cause, uint32_t cat, uint64_t now);

#endif
