/* guardpanel drawing: fonts baked with stb_truetype, simple primitives.
 * Copyright 2026 guardline authors. MIT licence. */
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include "panel_gfx.h"

#ifndef GL_FONT_DIR
#define GL_FONT_DIR "/usr/share/guardline/fonts"
#endif



#ifndef GL_FONT_DIR
#define GL_FONT_DIR "/usr/share/guardline/fonts"
#endif


SDL_Renderer *ren;
font_t f_small, f_body, f_label, f_big, f_mono;

int load_font(font_t *f, const char *file, float px)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s", getenv("GL_FONT_DIR") ? getenv("GL_FONT_DIR") : GL_FONT_DIR, file);
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        fprintf(stderr, "guardpanel: font %s: %s\n", path, strerror(errno));
        return -1;
    }
    fseek(fp, 0, SEEK_END);
    long n = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    unsigned char *ttf = malloc((size_t)n);
    if (!ttf || fread(ttf, 1, (size_t)n, fp) != (size_t)n) {
        fclose(fp);
        return -1;
    }
    fclose(fp);
    const int bw = 1024, bh = px > 40 ? 512 : 256;
    unsigned char *alpha = calloc((size_t)(bw * bh), 1);
    stbtt_BakeFontBitmap(ttf, 0, px, alpha, bw, bh, 32, 96, f->cd);
    stbtt_fontinfo info;
    stbtt_InitFont(&info, ttf, 0);
    int asc, desc, gap;
    stbtt_GetFontVMetrics(&info, &asc, &desc, &gap);
    f->ascent = (int)lroundf((float)asc * stbtt_ScaleForPixelHeight(&info, px));
    f->px = px;
    Uint32 *rgba = malloc((size_t)(bw * bh) * 4);
    for (int i = 0; i < bw * bh; i++)
        rgba[i] = 0x00FFFFFFu | ((Uint32)alpha[i] << 24);
    f->tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, bw, bh);
    SDL_UpdateTexture(f->tex, NULL, rgba, bw * 4);
    SDL_SetTextureBlendMode(f->tex, SDL_BLENDMODE_BLEND);
    free(rgba);
    free(alpha);
    free(ttf);
    return 0;
}

int text_w(font_t *f, const char *s)
{
    float x = 0, y = 0;
    for (; *s; s++) {
        if (*s < 32 || *s > 126) continue;
        stbtt_aligned_quad q;
        stbtt_GetBakedQuad(f->cd, 1024, f->px > 40 ? 512 : 256, *s - 32, &x, &y, &q, 1);
    }
    return (int)x;
}

/* draws with the top of the capitals at y */
int text(font_t *f, int x, int y, rgb_t c, const char *s)
{
    float fx = (float)x, fy = (float)(y + f->ascent);
    SDL_SetTextureColorMod(f->tex, c.r, c.g, c.b);
    for (; *s; s++) {
        if (*s < 32 || *s > 126) continue;
        stbtt_aligned_quad q;
        stbtt_GetBakedQuad(f->cd, 1024, f->px > 40 ? 512 : 256, *s - 32, &fx, &fy, &q, 1);
        SDL_Rect src = {(int)(q.s0 * 1024), (int)(q.t0 * (f->px > 40 ? 512 : 256)),
                        (int)((q.s1 - q.s0) * 1024), (int)((q.t1 - q.t0) * (f->px > 40 ? 512 : 256))};
        SDL_Rect dst = {(int)q.x0, (int)q.y0, (int)(q.x1 - q.x0), (int)(q.y1 - q.y0)};
        SDL_RenderCopy(ren, f->tex, &src, &dst);
    }
    return (int)fx;
}

void color(rgb_t c, Uint8 a)
{
    SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, a);
}

void fill(int x, int y, int w, int h, rgb_t c)
{
    color(c, 255);
    SDL_Rect r = {x, y, w, h};
    SDL_RenderFillRect(ren, &r);
}

/* thick line as a run of squares; dash > 0 alternates yellow and black */
void thick_line_c(float x0, float y0, float x1, float y1, int t, int dash, float *phase,
                         rgb_t on, rgb_t off)
{
    float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
    int steps = (int)len + 1;
    for (int i = 0; i <= steps; i++) {
        float u = (float)i / (float)steps;
        float p = *phase + u * len;
        rgb_t c = dash && ((int)(p / (float)dash) & 1) ? off : on;
        fill((int)(x0 + dx * u) - t / 2, (int)(y0 + dy * u) - t / 2, t, t, c);
    }
    *phase += len;
}

void thick_line(float x0, float y0, float x1, float y1, int t, int dash, float *phase)
{
    thick_line_c(x0, y0, x1, y1, t, dash, phase, C_TAPE, C_BLACK);
}

void tick_or_cross(int x, int y, int ok)
{
    float ph = 0;
    fill(x, y, 20, 20, ok ? C_RUN : C_STOP);
    if (ok) {
        thick_line_c(x + 4, y + 10, x + 8, y + 14, 3, 0, &ph, C_TEXT, C_TEXT);
        thick_line_c(x + 8, y + 14, x + 15, y + 5, 3, 0, &ph, C_TEXT, C_TEXT);
    } else {
        thick_line_c(x + 5, y + 5, x + 15, y + 15, 3, 0, &ph, C_TEXT, C_TEXT);
        thick_line_c(x + 15, y + 5, x + 5, y + 15, 3, 0, &ph, C_TEXT, C_TEXT);
    }
}

