/*
 * The vision side of the heartbeat: owns the claim, the sequence number
 * and the nonce, so a caller only says what it saw in a frame.
 */
#ifndef GL_CHANNEL_H
#define GL_CHANNEL_H

#include "gl_client.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    gl_client_t *c;
    uint32_t seq;
    uint32_t nonce;
    uint32_t hb_timeout_ms;
    uint32_t max_frame_age_ms;
    gl_permit_reply_t last;
} gl_channel_t;

int  glch_open(gl_channel_t *ch, const char *path, const char *name);
/* One permit for one analysed frame. Returns 0 or errno; ch->last holds
 * the driver's reply (state, accepted, deadline). */
int  glch_send(gl_channel_t *ch, uint32_t flags, uint16_t occupants,
               uint16_t blind_code, uint64_t frame_ns, uint64_t decided_ns);
void glch_close(gl_channel_t *ch);
uint64_t glch_now(void);

#ifdef __cplusplus
}
#endif
#endif
