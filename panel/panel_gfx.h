/* Drawing for guardpanel: palette, baked fonts, primitives. */
#ifndef GL_PANEL_GFX_H
#define GL_PANEL_GFX_H

#include <SDL.h>

#include "third_party/stb_truetype.h" /* declarations; the implementation is in panel_gfx.c */

/* ---- palette: a machine-side panel, read at a distance -------------------- */
typedef struct { Uint8 r, g, b; } rgb_t;
#define C_BG ((rgb_t){0x15, 0x17, 0x1A})     /* graphite */
#define C_LINE ((rgb_t){0x33, 0x37, 0x3D})
#define C_TEXT ((rgb_t){0xE8, 0xE6, 0xE1})    /* warm white */
#define C_DIM ((rgb_t){0x8D, 0x91, 0x96})
#define C_RUN ((rgb_t){0x2E, 0x8B, 0x57})     /* sea green */
#define C_STOP ((rgb_t){0xC4, 0x2B, 0x1C})    /* signal red */
#define C_READY ((rgb_t){0x1F, 0x5F, 0xB4})   /* instruction blue */
#define C_FAULT ((rgb_t){0xE0, 0x8A, 0x00})   /* amber */
#define C_TAPE ((rgb_t){0xF2, 0xC2, 0x00})    /* hazard yellow */
#define C_BLACK ((rgb_t){0x0B, 0x0B, 0x0B})

typedef struct {
    SDL_Texture *tex;
    stbtt_bakedchar cd[96];
    float px;
    int ascent;
} font_t;

extern SDL_Renderer *ren;
extern font_t f_small, f_body, f_label, f_big, f_mono;

int load_font(font_t *f, const char *file, float px);
int text_w(font_t *f, const char *s);
int text(font_t *f, int x, int y, rgb_t c, const char *s); /* y = top of capitals */
void color(rgb_t c, Uint8 a);
void fill(int x, int y, int w, int h, rgb_t c);
void thick_line_c(float x0, float y0, float x1, float y1, int t, int dash, float *phase, rgb_t on, rgb_t off);
void thick_line(float x0, float y0, float x1, float y1, int t, int dash, float *phase);
void tick_or_cross(int x, int y, int ok);

#endif
