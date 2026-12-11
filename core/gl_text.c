/*
 * Names, the text that `cat /dev/estop` prints, and the text commands that
 * `echo ... > /dev/estop` accepts.
 *
 * Copyright 2026 guardline authors. MIT licence.
 */
#include "gl_text.h"

#include <stdio.h>
#include <string.h>

const char *gl_state_name(uint32_t s)
{
    switch (s) {
    case GL_STATE_STOPPED: return "STOPPED";
    case GL_STATE_RUN: return "RUN";
    case GL_STATE_STOPPING: return "STOPPING";
    case GL_STATE_FAULT: return "FAULT";
    default: return "UNKNOWN";
    }
}

const char *gl_cause_name(uint32_t bit)
{
    switch (bit) {
    case 0: return "none";
    case GL_CAUSE_POWER_UP: return "power-up";
    case GL_CAUSE_ZONE_OCCUPIED: return "zone-occupied";
    case GL_CAUSE_VIEW_BLIND: return "camera-blind";
    case GL_CAUSE_HEARTBEAT_LATE: return "heartbeat-late";
    case GL_CAUSE_PERMIT_INVALID: return "permit-invalid";
    case GL_CAUSE_CHANNEL_CLOSED: return "vision-closed";
    case GL_CAUSE_NO_CHANNEL: return "no-vision";
    case GL_CAUSE_ESTOP_PRESSED: return "estop-pressed";
    case GL_CAUSE_DOOR_OPEN: return "door-open";
    case GL_CAUSE_OPERATOR_STOP: return "operator-stop";
    case GL_CAUSE_VISION_ABANDONED: return "vision-abandoned";
    case GL_CAUSE_ESTOP_MISMATCH: return "estop-mismatch";
    case GL_CAUSE_FEEDBACK: return "relay-feedback";
    case GL_CAUSE_HW_ERROR: return "gpio-error";
    default: return "unknown";
    }
}

char *gl_causes_str(uint32_t causes, char *buf, unsigned len)
{
    unsigned used = 0;
    if (len == 0)
        return buf;
    buf[0] = 0;
    if (!causes) {
        snprintf(buf, len, "none");
        return buf;
    }
    for (unsigned i = 0; i < 32; i++) {
        uint32_t bit = 1u << i;
        if (!(causes & bit))
            continue;
        int n = snprintf(buf + used, len - used, "%s%s", used ? " " : "",
                         gl_cause_name(bit));
        if (n < 0 || (unsigned)n >= len - used)
            break;
        used += (unsigned)n;
    }
    return buf;
}

static double ms_between(uint64_t later, uint64_t earlier)
{
    if (!earlier || later < earlier)
        return -1.0;
    return (double)(later - earlier) / 1e6;
}

int gl_format_status(const gl_status_t *s, char *buf, unsigned len)
{
    char a[256], b[64];
    int n = 0;
#define PUT(...)                                                             \
    do {                                                                     \
        int k_ = snprintf(buf + n, len > (unsigned)n ? len - (unsigned)n : 0, \
                          __VA_ARGS__);                                      \
        if (k_ > 0) n += k_;                                                 \
    } while (0)

    PUT("state     %s %s\n", gl_state_name(s->state),
        s->state == GL_STATE_RUN ? "power-permitted" : gl_cause_name(s->latched));
    PUT("since     %.1f s\n", ms_between(s->now_ns, s->state_since_ns) / 1000.0);
    PUT("first-out %s\n", gl_cause_name(s->latched));
    PUT("active    %s\n", gl_causes_str(s->active, a, sizeof a));
    if (s->state == GL_STATE_RUN)
        PUT("reset     not needed\n");
    else if (s->state == GL_STATE_FAULT)
        PUT("reset     acknowledge the fault first\n");
    else
        PUT("reset     %s\n", s->reset_ready ? "ready" : "blocked");
    PUT("outputs   power %s, stop-request %s\n",
        (s->outputs & GL_OUT_POWER) ? "on" : "off",
        (s->outputs & GL_OUT_STOPREQ) ? "on" : "off");
    PUT("inputs    estop-a %s, estop-b %s, door %s, reset %s, relays %s\n",
        (s->inputs & GL_IN_ESTOP_A_OK) ? "ok" : "open",
        (s->inputs & GL_IN_ESTOP_B_OK) ? "ok" : "open",
        (s->inputs & GL_IN_DOOR_OK) ? "closed" : "open",
        (s->inputs & GL_IN_RESET) ? "held" : "up",
        (s->inputs & GL_IN_FB_OPEN) ? "released" : "closed");
    if (s->channel_owner) {
        snprintf(b, sizeof b, "%.0f ms", ms_between(s->now_ns, s->last_permit_ns));
        PUT("vision    %s pid %u, last permit %s ago, %u in zone\n",
            s->channel_name[0] ? s->channel_name : "?", s->channel_owner, b,
            s->occupants);
    } else {
        PUT("vision    none\n");
    }
    PUT("permits   ok %u, rejected %u\n", s->permits_ok, s->permits_rejected);
    PUT("stops     %u\n", s->stops);
    for (unsigned i = 0; i < s->history_len && i < GL_HISTORY; i++)
        PUT("  %8.1f s ago  %s\n",
            ms_between(s->now_ns, s->history[i].at_ns) / 1000.0,
            gl_cause_name(s->history[i].cause));
#undef PUT
    return n;
}

int gl_parse_command(const char *text, unsigned len)
{
    char w[16];
    unsigned i = 0, j = 0;
    while (i < len && (text[i] == ' ' || text[i] == '\t'))
        i++;
    while (i < len && j < sizeof w - 1 && text[i] > ' ')
        w[j++] = text[i++];
    w[j] = 0;
    while (i < len && (text[i] == ' ' || text[i] == '\t' || text[i] == '\n' ||
                       text[i] == '\r'))
        i++;
    if (i != len)
        return GL_TEXT_BAD; /* trailing words */
    if (!strcmp(w, "reset")) return GL_TEXT_RESET;
    if (!strcmp(w, "ack")) return GL_TEXT_ACK;
    if (!strcmp(w, "stop")) return GL_TEXT_STOP;
    return GL_TEXT_BAD;
}
