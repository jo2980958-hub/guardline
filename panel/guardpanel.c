/*
 * guardpanel: the operator panel beside the machine.
 *
 * Reads the driver (/dev/estop status) and the vision page (shared memory)
 * and shows: what the camera sees with the danger zone marked, whether the
 * machine may run, why it stopped, what still blocks a reset, and two
 * buttons, RESET and STOP. It holds no safety function: it can only ask the
 * driver to reset (needs the guardline/reset ability) or to stop.
 *
 * Keys: R reset, A acknowledge fault, S or Space stop, Esc quit.
 * Headless capture: --shot out.bmp [--after ms] renders once to a file.
 *
 * Copyright 2026 guardline authors. MIT licence.
 */
#include <SDL.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include "panel_gfx.h"
#include "gl_client.h"
#include "guardline/view.h"

#define W 1280
#define H 720

/* ---- data ------------------------------------------------------------------ */

static gl_view_t *view_map(void)
{
    int fd = shm_open(GL_VIEW_SHM, O_RDONLY, 0);
    if (fd < 0) return NULL;
    void *m = mmap(NULL, sizeof(gl_view_t), PROT_READ, MAP_SHARED, fd, 0);
    close(fd);
    return m == MAP_FAILED ? NULL : m;
}

/* copy under the sequence lock; returns 0 if a stable copy was taken */
static int view_copy(const gl_view_t *src, gl_view_t *dst)
{
    for (int tries = 0; tries < 4; tries++) {
        uint32_t a = __atomic_load_n(&src->seq, __ATOMIC_ACQUIRE);
        if (a & 1) continue;
        memcpy(dst, src, sizeof *dst);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (__atomic_load_n(&src->seq, __ATOMIC_ACQUIRE) == a && dst->magic == GL_VIEW_MAGIC)
            return 0;
    }
    return -1;
}

static uint64_t mono_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static const char *say_cause(uint32_t c)
{
    switch (c) {
    case GL_CAUSE_POWER_UP: return "Started up: reset needed";
    case GL_CAUSE_ZONE_OCCUPIED: return "Person in the danger zone";
    case GL_CAUSE_VIEW_BLIND: return "Camera could not see";
    case GL_CAUSE_HEARTBEAT_LATE: return "Vision fell silent";
    case GL_CAUSE_PERMIT_INVALID: return "Vision sent a bad message";
    case GL_CAUSE_CHANNEL_CLOSED: return "Vision process stopped";
    case GL_CAUSE_NO_CHANNEL: return "No vision process";
    case GL_CAUSE_ESTOP_PRESSED: return "Emergency stop pressed";
    case GL_CAUSE_DOOR_OPEN: return "Guard door opened";
    case GL_CAUSE_OPERATOR_STOP: return "Stopped from this panel";
    case GL_CAUSE_VISION_ABANDONED: return "Vision abandoned";
    case GL_CAUSE_ESTOP_MISMATCH: return "E-stop channels disagree";
    case GL_CAUSE_FEEDBACK: return "Relay did not follow";
    case GL_CAUSE_HW_ERROR: return "GPIO not answering";
    default: return "";
    }
}

static const char *say_blind(uint32_t b)
{
    switch (b) {
    case GL_BLIND_MOVED: return "The camera has moved since the zone was drawn";
    case GL_BLIND_BLOCKED: return "The lens looks blocked";
    case GL_BLIND_DARK: return "Too dark to see anyone";
    case GL_BLIND_FROZEN: return "The picture has frozen";
    default: return "No picture from the camera";
    }
}

/* ---- widgets ---------------------------------------------------------------- */

typedef struct { int x, y, w, h; } box_t;

static int hit(box_t b, int x, int y) { return x >= b.x && y >= b.y && x < b.x + b.w && y < b.y + b.h; }

static void draw_view(const gl_view_t *v, int have, SDL_Texture *cam, uint64_t now)
{
    const int X = 24, Y = 72, VW = 800, VH = 450;
    fill(X - 2, Y - 2, VW + 4, VH + 4, C_LINE);
    int fresh = have && now - v->decided_ns < 500000000ull;
    if (have) {
        SDL_UpdateTexture(cam, NULL, v->rgb, GL_VIEW_W * 3);
        SDL_Rect d = {X, Y, VW, VH};
        SDL_RenderCopy(ren, cam, NULL, &d);
    } else {
        fill(X, Y, VW, VH, C_BLACK);
    }

    if (have && v->zone_n >= 3) {
        /* the zone: translucent red when someone is inside, hazard tape edge */
        if (v->occupants && fresh) {
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
            float minx = 1, maxx = 0, miny = 1, maxy = 0;
            for (uint32_t i = 0; i < v->zone_n; i++) {
                minx = fminf(minx, v->zone[i][0]); maxx = fmaxf(maxx, v->zone[i][0]);
                miny = fminf(miny, v->zone[i][1]); maxy = fmaxf(maxy, v->zone[i][1]);
            }
            color(C_STOP, 70);
            for (int py = (int)(Y + miny * VH); py <= (int)(Y + maxy * VH); py++) {
                /* scanline fill of the polygon */
                float xs[GL_VIEW_MAXPTS];
                int n = 0;
                float fy = ((float)py - Y) / VH;
                for (uint32_t i = 0, j = v->zone_n - 1; i < v->zone_n; j = i++) {
                    float yi = v->zone[i][1], yj = v->zone[j][1];
                    if ((yi > fy) != (yj > fy))
                        xs[n++] = v->zone[i][0] + (fy - yi) * (v->zone[j][0] - v->zone[i][0]) / (yj - yi);
                }
                for (int a = 0; a + 1 < n; a += 2) {
                    float l = fminf(xs[a], xs[a + 1]), r = fmaxf(xs[a], xs[a + 1]);
                    SDL_RenderDrawLine(ren, (int)(X + l * VW), py, (int)(X + r * VW), py);
                }
            }
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
        }
        float phase = 0;
        for (uint32_t i = 0; i < v->zone_n; i++) {
            uint32_t j = (i + 1) % v->zone_n;
            thick_line(X + v->zone[i][0] * VW, Y + v->zone[i][1] * VH, X + v->zone[j][0] * VW,
                       Y + v->zone[j][1] * VH, 5, 14, &phase);
        }
    }

    if (have && fresh && v->blind_code == GL_BLIND_NONE) {
        for (uint32_t i = 0; i < v->nboxes; i++) {
            const gl_view_box_t *b = &v->boxes[i];
            int x1 = X + (int)(b->x1 * VW), y1 = Y + (int)(b->y1 * VH);
            int x2 = X + (int)(b->x2 * VW), y2 = Y + (int)(b->y2 * VH);
            rgb_t c = b->inside ? C_STOP : C_TEXT;
            int t = b->inside ? 3 : 1;
            int cl = (x2 - x1) / 4;
            /* corner brackets, so the person stays visible */
            fill(x1, y1, cl, t, c); fill(x1, y1, t, cl, c);
            fill(x2 - cl, y1, cl, t, c); fill(x2 - t, y1, t, cl, c);
            fill(x1, y2 - t, cl, t, c); fill(x1, y2 - cl, t, cl, c);
            fill(x2 - cl, y2 - t, cl, t, c); fill(x2 - t, y2 - cl, t, cl, c);
            if (b->inside == 2) /* caught by the reach rule: say why */
                text(&f_small, x1, y1 - 20 < Y ? y2 + 4 : y1 - 20, C_STOP, "reaching in");
        }
    }

    if (!fresh || (have && v->blind_code != GL_BLIND_NONE)) {
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
        color(C_BLACK, 190);
        SDL_Rect r = {X, Y, VW, VH};
        SDL_RenderFillRect(ren, &r);
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
        const char *msg = !fresh ? "No picture from the vision process" : say_blind(v->blind_code);
        text(&f_label, X + (VW - text_w(&f_label, msg)) / 2, Y + VH / 2 - 30, C_FAULT, msg);
        const char *sub = "The machine stays stopped until the camera can see the zone again.";
        text(&f_body, X + (VW - text_w(&f_body, sub)) / 2, Y + VH / 2 + 10, C_TEXT, sub);
    }

    /* caption row under the picture */
    char cap[128];
    if (have && fresh && v->blind_code == GL_BLIND_NONE && !v->occupants && !(v->flags & GL_PERMIT_ZONE_CLEAR))
        snprintf(cap, sizeof cap, "Nobody seen in the zone; holding a moment before calling it clear");
    else if (have && fresh && v->blind_code == GL_BLIND_NONE)
        snprintf(cap, sizeof cap, "%u %s in the zone", v->occupants, v->occupants == 1 ? "person" : "people");
    else
        snprintf(cap, sizeof cap, "zone not being watched");
    text(&f_body, X, Y + VH + 12, v->occupants && fresh ? C_STOP : C_DIM, cap);
}

typedef struct {
    int state_known;
    gl_status_t s;
    char note[128];
    uint64_t note_until;
} ui_t;

static box_t B_RESET = {848, 560, 196, 112}, B_STOP = {1060, 560, 196, 112};

static void draw_side(ui_t *u, uint64_t now)
{
    const gl_status_t *s = &u->s;
    const int X = 848, Wd = 408;

    /* state tile */
    rgb_t c;
    const char *word, *sub;
    if (!u->state_known) {
        c = C_FAULT; word = "NO DRIVER"; sub = "/dev/estop is not answering";
    } else if (s->state == GL_STATE_RUN) {
        c = C_RUN; word = "RUNNING"; sub = "Zone clear. Power permitted.";
    } else if (s->state == GL_STATE_STOPPING) {
        c = C_FAULT; word = "STOPPING"; sub = say_cause(s->latched);
    } else if (s->state == GL_STATE_FAULT) {
        c = ((now / 500000000ull) & 1) ? C_FAULT : (rgb_t){0x9A, 0x5E, 0x00};
        word = "FAULT"; sub = say_cause(s->latched);
    } else if (s->reset_ready) {
        c = C_READY; word = "PRESS RESET"; sub = say_cause(s->latched);
    } else if (s->active & GL_CAUSE_VISION_ABANDONED) {
        /* the driver gave up on a vision process that keeps dying */
        c = C_STOP; word = "STOPPED"; sub = "Vision abandoned - machine held STOPPED";
    } else {
        c = C_STOP; word = "STOPPED"; sub = say_cause(s->latched);
    }
    fill(X, 72, Wd, 180, c);
    text(&f_small, X + 20, 88, C_TEXT, u->state_known && s->state != GL_STATE_RUN ? "STOPPED BECAUSE" : "STATE");
    text(&f_big, X + 18, 112, C_TEXT, word);
    text(&f_label, X + 20, 196, C_TEXT, sub);
    uint32_t other = u->state_known && s->state != GL_STATE_RUN
                         ? s->active & ~s->latched & ~GL_CAUSE_VISION_ABANDONED : 0;
    if (other) {
        char also[128];
        uint32_t first = other & -other, rest = other & ~first;
        if (rest)
            snprintf(also, sizeof also, "Now also: %s, %s", say_cause(first), say_cause(rest & -rest));
        else
            snprintf(also, sizeof also, "Now also: %s", say_cause(first));
        text(&f_body, X + 20, 226, C_TEXT, also);
    }

    /* what a reset needs */
    int y = 268;
    text(&f_small, X, y, C_DIM, s->state == GL_STATE_RUN ? "KEEPING IT RUNNING" : "BEFORE A RESET");
    y += 26;
    struct { const char *label; int ok; } rows[] = {
        /* with no vision process nobody knows, so it is not "clear" */
        {"Danger zone clear", s->channel_owner && !(s->active & GL_CAUSE_ZONE_OCCUPIED) &&
                                  !(s->active & GL_CAUSE_VIEW_BLIND)},
        {"Camera can see the zone", !(s->active & GL_CAUSE_VIEW_BLIND) && s->channel_owner},
        {"Vision heartbeat on time", s->channel_owner && now > 0 && s->now_ns - s->last_permit_ns < 200000000ull},
        {"Emergency stop released", (s->inputs & (GL_IN_ESTOP_A_OK | GL_IN_ESTOP_B_OK)) == (GL_IN_ESTOP_A_OK | GL_IN_ESTOP_B_OK)},
        {"Guard door closed", (s->inputs & GL_IN_DOOR_OK) != 0},
        {"No latched fault", s->state != GL_STATE_FAULT},
        {"Vision not abandoned", !(s->active & GL_CAUSE_VISION_ABANDONED)},
    };
    for (unsigned i = 0; i < sizeof rows / sizeof rows[0]; i++) {
        int ok = u->state_known && rows[i].ok;
        tick_or_cross(X, y + 1, ok);
        text(&f_body, X + 32, y, C_TEXT, rows[i].label);
        y += 32;
    }

    /* lines: what the driver is actually doing to the hardware */
    y += 8;
    fill(X, y, Wd, 1, C_LINE);
    y += 12;
    char lines[128];
    snprintf(lines, sizeof lines, "K1 K2 %s    STOP REQ %s    RELAYS %s",
             (s->outputs & GL_OUT_POWER) ? "ON " : "OFF", (s->outputs & GL_OUT_STOPREQ) ? "ON " : "OFF",
             (s->inputs & GL_IN_FB_OPEN) ? "RELEASED" : "CLOSED");
    text(&f_mono, X, y, C_TEXT, lines);

    /* buttons */
    int fault = u->state_known && s->state == GL_STATE_FAULT;
    int ready = u->state_known && s->reset_ready;
    int running = u->state_known && s->state == GL_STATE_RUN;
    rgb_t rc = fault ? C_FAULT : (ready ? C_READY : C_LINE);
    fill(B_RESET.x, B_RESET.y, B_RESET.w, B_RESET.h, rc);
    const char *rl = fault ? "ACKNOWLEDGE" : "RESET";
    text(&f_label, B_RESET.x + (B_RESET.w - text_w(&f_label, rl)) / 2, B_RESET.y + 30, C_TEXT, rl);
    const char *rk = fault ? "after the cause is cleared" : running ? "" : ready ? "ready" : "not ready";
    text(&f_small, B_RESET.x + (B_RESET.w - text_w(&f_small, rk)) / 2, B_RESET.y + 72,
         ready || fault ? C_TEXT : C_DIM, rk);

    /* An operator stop, not an emergency stop: red on yellow is reserved
     * for e-stop devices (IEC 60204-1, ISO 13850), so this is plain red. */
    fill(B_STOP.x, B_STOP.y, B_STOP.w, B_STOP.h, C_STOP);
    text(&f_label, B_STOP.x + (B_STOP.w - text_w(&f_label, "STOP")) / 2, B_STOP.y + 30, C_TEXT, "STOP");
    text(&f_small, B_STOP.x + (B_STOP.w - text_w(&f_small, "operator stop")) / 2, B_STOP.y + 72, C_TEXT,
         "operator stop");

    if (u->note[0] && now < u->note_until)
        text(&f_body, X, 690, C_FAULT, u->note);
}

static void draw_log(const gl_status_t *s, int known)
{
    const int X = 24, Y = 566;
    text(&f_small, X, Y, C_DIM, "RECENT STOPS");
    if (!known || s->history_len == 0) {
        text(&f_body, X, Y + 26, C_DIM, "None since the driver started.");
        return;
    }
    for (unsigned i = 0; i < s->history_len && i < 4; i++) {
        double ago = (double)(s->now_ns - s->history[i].at_ns) / 1e9;
        char t[32];
        if (ago < 60) snprintf(t, sizeof t, "%.0f s ago", ago);
        else if (ago < 3600) snprintf(t, sizeof t, "%.0f min ago", ago / 60);
        else snprintf(t, sizeof t, "%.1f h ago", ago / 3600);
        text(&f_mono, X, Y + 26 + (int)i * 28, C_DIM, t);
        text(&f_body, X + 130, Y + 24 + (int)i * 28, i == 0 ? C_TEXT : C_DIM, say_cause(s->history[i].cause));
    }
}

static void act(ui_t *u, gl_client_t **c, int what, uint64_t now)
{
    if (!*c) return;
    int err = what == 'r' ? glc_reset(*c, GL_SRC_PANEL) : what == 'a' ? glc_ack(*c) : glc_stop(*c);
    if (err && !(what == 's' && err == EALREADY)) {
        if (err == EAGAIN && what == 'r') {
            uint32_t a = u->s.active ? u->s.active : u->s.latched;
            uint32_t bit = a & -a;
            snprintf(u->note, sizeof u->note, "Reset refused: %s", bit ? say_cause(bit) : "not ready yet");
            if (bit == GL_CAUSE_ZONE_OCCUPIED || (!u->s.active && u->s.channel_owner))
                snprintf(u->note, sizeof u->note, "Reset refused: zone not yet confirmed clear");
        } else {
            snprintf(u->note, sizeof u->note, "%s", glc_explain(err));
        }
        u->note_until = now + 4000000000ull;
    }
}

int main(int argc, char **argv)
{
    const char *shot = NULL, *dev = NULL, *station = "Zone 1";
    int after_ms = 1500, windowed = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--shot") && i + 1 < argc) shot = argv[++i];
        else if (!strcmp(argv[i], "--after") && i + 1 < argc) after_ms = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--estop") && i + 1 < argc) dev = argv[++i];
        else if (!strcmp(argv[i], "--window")) windowed = 1;
        else if (!strcmp(argv[i], "--station") && i + 1 < argc) station = argv[++i];
        else {
            fprintf(stderr, "usage: guardpanel [--window] [--station NAME] [--estop PATH] [--shot out.bmp [--after ms]]\n");
            return 2;
        }
    }
    SDL_Window *win = NULL;
    SDL_Surface *surf = NULL;
    if (shot) {
        surf = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_ARGB8888);
        ren = SDL_CreateSoftwareRenderer(surf);
    } else {
        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            fprintf(stderr, "guardpanel: SDL_Init: %s\n", SDL_GetError());
            return 1;
        }
        win = SDL_CreateWindow("guardline", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W, H,
                               windowed ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
        ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC) : NULL;
        if (ren) SDL_RenderSetLogicalSize(ren, W, H);
    }
    if (!ren) {
        fprintf(stderr, "guardpanel: renderer: %s\n", SDL_GetError());
        return 1;
    }
    if (load_font(&f_small, "IBMPlexSansCondensed-SemiBold.ttf", 15) ||
        load_font(&f_body, "IBMPlexSansCondensed-Regular.ttf", 20) ||
        load_font(&f_label, "IBMPlexSansCondensed-SemiBold.ttf", 26) ||
        load_font(&f_big, "IBMPlexSansCondensed-SemiBold.ttf", 76) ||
        load_font(&f_mono, "IBMPlexMono-Medium.ttf", 16))
        return 1;
    SDL_Texture *cam = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING,
                                         GL_VIEW_W, GL_VIEW_H);

    gl_client_t *c = NULL;
    const gl_view_t *vmap = NULL;
    static gl_view_t v;
    ui_t u;
    memset(&u, 0, sizeof u);
    uint64_t start = mono_ns();
    for (int running = 1; running;) {
        uint64_t now = mono_ns();
        SDL_Event e;
        while (!shot && SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = 0;
            if (e.type == SDL_KEYDOWN) {
                SDL_Keycode k = e.key.keysym.sym;
                if (k == SDLK_ESCAPE) running = 0;
                else if (k == SDLK_r) act(&u, &c, 'r', now);
                else if (k == SDLK_a) act(&u, &c, 'a', now);
                else if (k == SDLK_s || k == SDLK_SPACE) act(&u, &c, 's', now);
            }
            if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_FINGERDOWN) {
                int x, y;
                if (e.type == SDL_FINGERDOWN) { x = (int)(e.tfinger.x * W); y = (int)(e.tfinger.y * H); }
                else { x = e.button.x; y = e.button.y; }
                if (hit(B_STOP, x, y)) act(&u, &c, 's', now);
                else if (hit(B_RESET, x, y)) act(&u, &c, u.s.state == GL_STATE_FAULT ? 'a' : 'r', now);
            }
        }
        if (!c && glc_open(dev, &c) != 0) c = NULL;
        u.state_known = c && glc_status(c, &u.s) == 0;
        if (!u.state_known && c) { glc_close(c); c = NULL; }
        if (!vmap) vmap = view_map();
        int have = vmap && view_copy(vmap, &v) == 0;

        color(C_BG, 255);
        SDL_RenderClear(ren);
        /* header */
        text(&f_label, 24, 22, C_TEXT, "guardline");
        text(&f_body, 24 + text_w(&f_label, "guardline") + 16, 26, C_DIM, station);
        fill(24, 58, W - 48, 1, C_LINE);

        draw_view(&v, have, cam, now);
        draw_log(&u.s, u.state_known);
        draw_side(&u, now);

        if (shot && now - start >= (uint64_t)after_ms * 1000000ull) {
            SDL_RenderPresent(ren);
            if (SDL_SaveBMP(surf, shot) != 0) {
                fprintf(stderr, "guardpanel: %s\n", SDL_GetError());
                return 1;
            }
            break;
        }
        SDL_RenderPresent(ren);
        if (shot) SDL_Delay(30);
    }
    if (c) glc_close(c);
    return 0;
}
