/*
 * guardline: public interface of the /dev/estop driver.
 *
 * Everything a client needs to talk to estopd lives here: devctl command
 * codes, the structures they carry, the stop causes and the state names.
 * The same structures travel over a Unix socket in the host adapter, so the
 * header must stay plain C with fixed-width fields and no pointers.
 *
 * Copyright 2026 guardline authors. MIT licence.
 */
#ifndef GUARDLINE_ESTOP_H
#define GUARDLINE_ESTOP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GL_DEVICE_PATH "/dev/estop"
#define GL_PROTO_VERSION 1u

/* ---- Machine state, as the driver sees it ------------------------------ */
typedef enum {
    GL_STATE_STOPPED = 0,  /* power off; a deliberate reset is needed       */
    GL_STATE_RUN = 1,      /* power permitted                               */
    GL_STATE_STOPPING = 2, /* category 1: stop requested, power still on    */
    GL_STATE_FAULT = 3,    /* power off; fault must be acknowledged first   */
} gl_state_t;

/* ---- Stop causes (bit mask) --------------------------------------------
 * "Conditions" stay set while the cause is present (a person in the zone,
 * a pressed button). "Events" latch a stop but are not themselves ongoing.
 */
enum {
    GL_CAUSE_POWER_UP        = 1u << 0,  /* event: driver started            */
    GL_CAUSE_ZONE_OCCUPIED   = 1u << 1,  /* condition: vision sees a person  */
    GL_CAUSE_VIEW_BLIND      = 1u << 2,  /* condition: vision cannot see     */
    GL_CAUSE_HEARTBEAT_LATE  = 1u << 3,  /* event: permit not refreshed      */
    GL_CAUSE_PERMIT_INVALID  = 1u << 4,  /* event: bad seq/response/stale    */
    GL_CAUSE_CHANNEL_CLOSED  = 1u << 5,  /* event: vision client went away   */
    GL_CAUSE_NO_CHANNEL      = 1u << 6,  /* condition: no vision client      */
    GL_CAUSE_ESTOP_PRESSED   = 1u << 7,  /* condition: e-stop circuit open   */
    GL_CAUSE_DOOR_OPEN       = 1u << 8,  /* condition: interlock open        */
    GL_CAUSE_OPERATOR_STOP   = 1u << 9,  /* event: stop from the panel       */
    GL_CAUSE_VISION_ABANDONED = 1u << 10, /* condition: vision lost too often; held
                                             until the driver restarts            */
    /* faults: need acknowledgement, then reset */
    GL_CAUSE_ESTOP_MISMATCH  = 1u << 16, /* fault: the two e-stop channels disagree */
    GL_CAUSE_FEEDBACK        = 1u << 17, /* fault: relay feedback contradicts output */
    GL_CAUSE_HW_ERROR        = 1u << 18, /* fault: GPIO read/write failed    */
};
#define GL_CAUSE_FAULT_MASK 0xFFFF0000u
#define GL_CAUSE_CONDITION_MASK                                                 \
    (GL_CAUSE_ZONE_OCCUPIED | GL_CAUSE_VIEW_BLIND | GL_CAUSE_NO_CHANNEL |       \
     GL_CAUSE_ESTOP_PRESSED | GL_CAUSE_DOOR_OPEN | GL_CAUSE_VISION_ABANDONED)

/* ---- Permit: the vision channel's heartbeat ----------------------------
 * The vision process must send one of these for every analysed frame, and
 * at least once per heartbeat timeout. A permit says "I looked at frame
 * <seq>, captured at <frame_ns>, and the zone was clear". It must carry the
 * response to the nonce from the previous reply, which proves the sender
 * is reading replies and not replaying a stale message.
 */
enum {
    GL_PERMIT_ZONE_CLEAR = 1u << 0,
    GL_PERMIT_VIEW_OK    = 1u << 1,
};

typedef struct {
    uint32_t seq;        /* strictly increasing per channel claim       */
    uint32_t response;   /* gl_respond(last nonce, seq)                 */
    uint32_t flags;      /* GL_PERMIT_*                                 */
    uint16_t occupants;  /* people inside the danger zone this frame    */
    uint16_t blind_code; /* vision's reason for VIEW_OK being clear     */
    uint64_t frame_ns;   /* CLOCK_MONOTONIC capture time of the frame   */
    uint64_t decided_ns; /* CLOCK_MONOTONIC time the decision was made  */
} gl_permit_t;

typedef struct {
    uint32_t nonce;       /* answer it in the next permit                */
    uint32_t state;       /* gl_state_t after this permit                */
    uint32_t accepted;    /* 1 if the permit was valid                   */
    uint32_t latched;     /* first-out cause of the current stop         */
    uint64_t deadline_ns; /* next permit must arrive before this         */
} gl_permit_reply_t;

/* ---- Claiming the vision channel ---------------------------------------
 * Exactly one client may own the vision channel. Closing the descriptor
 * (or dying, which closes it) is itself a stop cause.
 */
typedef struct {
    uint32_t proto_version; /* GL_PROTO_VERSION                          */
    uint32_t pid;
    char     name[24];      /* shown on the panel                        */
} gl_claim_t;

typedef struct {
    uint32_t nonce;         /* first nonce to answer                     */
    uint32_t hb_timeout_ms; /* the driver's heartbeat deadline           */
    uint32_t max_frame_age_ms;
    uint32_t reserved;
} gl_claim_reply_t;

/* ---- Status ------------------------------------------------------------ */
#define GL_HISTORY 16

typedef struct {
    uint64_t at_ns;      /* when the stop began                          */
    uint32_t cause;      /* first-out cause                              */
    uint32_t all_causes; /* every cause present at that moment           */
} gl_stop_record_t;

typedef struct {
    uint32_t state;           /* gl_state_t                              */
    uint32_t latched;         /* first-out cause of the current stop     */
    uint32_t active;          /* causes present right now                */
    uint32_t reset_ready;     /* 1 if a reset would be accepted now      */
    uint32_t outputs;         /* GL_OUT_* bits as commanded              */
    uint32_t inputs;          /* GL_IN_* bits as last read               */
    uint32_t channel_owner;   /* pid of the vision client, 0 if none     */
    uint32_t occupants;       /* from the last permit                    */
    uint64_t now_ns;
    uint64_t state_since_ns;
    uint64_t last_permit_ns;  /* arrival time of the last valid permit   */
    uint64_t last_frame_ns;   /* capture time carried in that permit     */
    uint32_t permits_ok;
    uint32_t permits_rejected;
    uint32_t stops;
    uint32_t history_len;
    char     channel_name[24];
    gl_stop_record_t history[GL_HISTORY]; /* newest first                */
} gl_status_t;

/* ---- Reset / acknowledge / operator stop -------------------------------- */
enum { GL_SRC_BUTTON = 1, GL_SRC_PANEL = 2, GL_SRC_CLI = 3 };

typedef struct {
    uint32_t source; /* GL_SRC_*                                         */
    uint32_t reserved;
} gl_request_t;

/* ---- Physical lines (logical meaning; polarity is configuration) -------- */
enum {
    GL_OUT_POWER   = 1u << 0, /* drives both safety relays K1 and K2      */
    GL_OUT_STOPREQ = 1u << 1, /* tells the machine controller to brake    */
};
enum {
    GL_IN_ESTOP_A_OK = 1u << 0, /* e-stop channel A loop closed (not pressed) */
    GL_IN_ESTOP_B_OK = 1u << 1, /* e-stop channel B loop closed               */
    GL_IN_DOOR_OK    = 1u << 2, /* guard door closed                          */
    GL_IN_RESET      = 1u << 3, /* reset button held                          */
    GL_IN_FB_OPEN    = 1u << 4, /* relay feedback: K1 and K2 both released    */
};

/* ---- Command codes ------------------------------------------------------
 * On QNX these are devctl() codes built with the <devctl.h> macros (8-bit
 * command 0x41..0x46 in class _DCMD_MISC), so the
 * kernel knows the direction and size of each transfer. The host adapter
 * uses the same numbers on its socket.
 */
#define GL_CMD_CLAIM    1
#define GL_CMD_PERMIT   2
#define GL_CMD_STATUS   3
#define GL_CMD_RESET    4
#define GL_CMD_ACKFAULT 5
#define GL_CMD_STOP     6

/* devctl() moves data both ways through one buffer, so the two-way
 * commands carry a union of the request and the reply. */
typedef union { gl_claim_t in; gl_claim_reply_t out; } gl_claim_io_t;
typedef union { gl_permit_t in; gl_permit_reply_t out; } gl_permit_io_t;

#if defined(__QNX__)
#include <devctl.h>
#define DCMD_ESTOP_CLAIM    __DIOTF(_DCMD_MISC, 0x40 + GL_CMD_CLAIM, gl_claim_io_t)
#define DCMD_ESTOP_PERMIT   __DIOTF(_DCMD_MISC, 0x40 + GL_CMD_PERMIT, gl_permit_io_t)
#define DCMD_ESTOP_STATUS   __DIOF(_DCMD_MISC, 0x40 + GL_CMD_STATUS, gl_status_t)
#define DCMD_ESTOP_RESET    __DIOT(_DCMD_MISC, 0x40 + GL_CMD_RESET, gl_request_t)
#define DCMD_ESTOP_ACKFAULT __DIOT(_DCMD_MISC, 0x40 + GL_CMD_ACKFAULT, gl_request_t)
#define DCMD_ESTOP_STOP     __DIOT(_DCMD_MISC, 0x40 + GL_CMD_STOP, gl_request_t)
#endif

/* The challenge response. Not cryptography: it proves the client saw the
 * driver's latest reply, so a wedged thread replaying an old "all clear"
 * cannot keep the machine running. */
static inline uint32_t gl_respond(uint32_t nonce, uint32_t seq)
{
    uint32_t x = (nonce ^ 0xA5C35A3Cu) * 0x9E3779B1u ^ seq;
    return (x << 13) | (x >> 19);
}

const char *gl_state_name(uint32_t state);
const char *gl_cause_name(uint32_t cause_bit); /* single bit */
/* Writes a space-separated list of cause names; returns buf. */
char *gl_causes_str(uint32_t causes, char *buf, unsigned len);

#ifdef __cplusplus
}
#endif
#endif
