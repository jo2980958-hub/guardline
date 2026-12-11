/* Vision channel helper. Copyright 2026 guardline authors. MIT licence. */
#include "gl_channel.h"

#include <string.h>
#include <time.h>

uint64_t glch_now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

int glch_open(gl_channel_t *ch, const char *path, const char *name)
{
    memset(ch, 0, sizeof *ch);
    int err = glc_open(path, &ch->c);
    if (err) return err;
    gl_claim_reply_t r;
    err = glc_claim(ch->c, name, &r);
    if (err) {
        glc_close(ch->c);
        ch->c = 0;
        return err;
    }
    ch->nonce = r.nonce;
    ch->hb_timeout_ms = r.hb_timeout_ms;
    ch->max_frame_age_ms = r.max_frame_age_ms;
    return 0;
}

int glch_send(gl_channel_t *ch, uint32_t flags, uint16_t occupants,
              uint16_t blind_code, uint64_t frame_ns, uint64_t decided_ns)
{
    gl_permit_t p;
    memset(&p, 0, sizeof p);
    p.seq = ++ch->seq;
    p.response = gl_respond(ch->nonce, p.seq);
    p.flags = flags;
    p.occupants = occupants;
    p.blind_code = blind_code;
    p.frame_ns = frame_ns;
    p.decided_ns = decided_ns;
    int err = glc_permit(ch->c, &p, &ch->last);
    if (!err)
        ch->nonce = ch->last.nonce;
    return err;
}

void glch_close(gl_channel_t *ch)
{
    glc_close(ch->c);
    ch->c = 0;
}
