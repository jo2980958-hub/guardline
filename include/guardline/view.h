/*
 * What the vision process publishes for the operator panel: the latest
 * frame (downscaled), the people it found, the zone, and its verdict.
 * A POSIX shared-memory object guarded by a sequence lock; the panel only
 * reads it. The stop decision never depends on this page.
 */
#ifndef GUARDLINE_VIEW_H
#define GUARDLINE_VIEW_H

#include <stdint.h>

#define GL_VIEW_SHM "/guardline-view"
#define GL_VIEW_MAGIC 0x474C5657u /* "GLVW" */
#define GL_VIEW_W 640
#define GL_VIEW_H 360
#define GL_VIEW_MAXBOX 24
#define GL_VIEW_MAXPTS 16

enum { GL_BLIND_NONE = 0, GL_BLIND_MOVED = 1, GL_BLIND_BLOCKED = 2, GL_BLIND_DARK = 3,
       GL_BLIND_FROZEN = 4, GL_BLIND_NO_FRAMES = 5 };

typedef struct {
    float x1, y1, x2, y2; /* normalised 0..1 */
    float score;
    uint32_t inside; /* 0 outside, 1 feet in the zone, 2 reaching in (box overlaps, feet outside) */
} gl_view_box_t;

typedef struct {
    uint32_t magic;
    uint32_t seq; /* odd while the writer is mid-update */
    uint32_t w, h;
    uint64_t frame_ns, decided_ns;
    uint32_t frame_index;
    uint32_t flags;      /* GL_PERMIT_* sent for this frame */
    uint32_t blind_code; /* GL_BLIND_* */
    uint32_t occupants;
    uint32_t nboxes;
    uint32_t zone_n;
    uint32_t driver_state; /* from the last permit reply */
    uint32_t accepted;
    float infer_ms;
    float fps;
    gl_view_box_t boxes[GL_VIEW_MAXBOX];
    float zone[GL_VIEW_MAXPTS][2]; /* normalised */
    uint8_t rgb[GL_VIEW_W * GL_VIEW_H * 3];
} gl_view_t;

#endif
