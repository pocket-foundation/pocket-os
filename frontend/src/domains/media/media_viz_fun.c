/* SPDX-License-Identifier: AGPL-3.0-only */
#include <SDL.h>
#include <math.h>
#include <stdint.h>
#include "core/draw.h"
#include "core/theme.h"
#include "domains/media/media_session.h"


void media_viz_render_fun(SDL_Renderer *r, int x, int y, int w, int h,
                          int style, int playing, double t,
                          const float *lv, const float *hd,
                          float loud, float beat, const theme_t *th);

static float clampf_fun(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static SDL_Color mix_col(SDL_Color a, SDL_Color b, float f) {
    f = clampf_fun(f, 0.0f, 1.0f);
    SDL_Color c = {
        (uint8_t)((float)a.r + ((float)b.r - (float)a.r) * f + 0.5f),
        (uint8_t)((float)a.g + ((float)b.g - (float)a.g) * f + 0.5f),
        (uint8_t)((float)a.b + ((float)b.b - (float)a.b) * f + 0.5f),
        255
    };
    return c;
}

static void draw_circle(SDL_Renderer *r, int cx, int cy, int rad, SDL_Color c) {
    if (rad <= 0) return;
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    for (int dy = -rad; dy <= rad; ++dy) {
        int dx = (int)sqrt((double)(rad * rad - dy * dy) + 0.25);
        SDL_RenderDrawLine(r, cx - dx, cy + dy, cx + dx, cy + dy);
    }
}

static void draw_line_w(SDL_Renderer *r, int x0, int y0, int x1, int y1,
                        int thick, SDL_Color c) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    int dx = abs(x1 - x0), dy = abs(y1 - y0), half = thick / 2;
    for (int k = -half; k <= half; ++k) {
        if (dx >= dy) SDL_RenderDrawLine(r, x0, y0 + k, x1, y1 + k);
        else          SDL_RenderDrawLine(r, x0 + k, y0, x1 + k, y1);
    }
}

/* 3. VIZ_LANTERNS: 9 swinging paper lanterns with warm pulsing glow */
static void viz_lanterns(SDL_Renderer *r, int x, int y, int w, int h, int playing,
                         double t, const float *lv, const float *hd, const theme_t *th) {
    const int n = 9;
    draw_hline(r, x, y + 4, w, th->border);
    for (int i = 0; i < n; ++i) {
        int b = (i * 39) / (n - 1);
        int ax = x + ((i + 1) * w) / (n + 1);
        int cord = h / 6 + (i % 3) * (h / 9);
        float sw = (playing ? 0.22f : 0.06f) * (float)sin(t * (1.7 + (i % 3) * 0.25) + i * 0.8);
        int lx = ax + (int)(sinf(sw) * (float)cord);
        int ly = y + 4 + (int)(cosf(sw) * (float)cord);
        SDL_SetRenderDrawColor(r, th->muted.r, th->muted.g, th->muted.b, 255);
        SDL_RenderDrawLine(r, ax, y + 4, lx, ly);

        int lw = w / 16; if (lw < 16) lw = 16;
        int lh = h / 4;  if (lh < 22) lh = 22;
        float glow = clampf_fun(0.25f + 0.75f * lv[b], 0.0f, 1.0f);
        draw_circle(r, lx, ly + lh / 2, lw, mix_col(th->bg, th->accent, glow * 0.24f));
        SDL_Color body = mix_col(th->surface, th->accent, glow);
        draw_rrect_bordered(r, lx - lw / 2, ly, lw, lh, lw / 3, 2, body, th->border);
        draw_circle(r, lx, ly + lh / 2, lw / 4, mix_col(th->accent, th->text, hd[b] * 0.8f));
        draw_rect(r, lx - lw / 4, ly - 2, lw / 2, 4, th->border);
        draw_rect(r, lx - lw / 4, ly + lh - 2, lw / 2, 4, th->border);
        draw_line_w(r, lx, ly + lh + 2, lx + (int)(sw * 18.0f), ly + lh + 12, 2, th->accent);
    }
}

/* 4. VIZ_MOON: Drifting flat clouds + expressive moon (wide eyes when loud, snooze quiet) */
static void viz_moon(SDL_Renderer *r, int x, int y, int w, int h, int playing,
                     double t, float loud, float beat, const theme_t *th) {
    for (int s = 0; s < 14; ++s) {
        int sx = x + ((s * 73 + 19) % w);
        int sy = y + ((s * 41 + 11) % (h / 2));
        float tw = 0.5f + 0.5f * (float)sin(t * 2.5 + s * 1.3);
        draw_rect(r, sx, sy, 3, 3, mix_col(th->bg, th->text, tw * 0.85f));
    }
    int cx = x + w / 2, cy = y + (h * 42) / 100;
    int mrad = (h < w ? h : w) / 4;
    if (mrad < 24) mrad = 24;
    draw_circle(r, cx, cy, mrad + 6 + (int)(beat * 6.0f), mix_col(th->bg, th->accent, 0.18f));
    SDL_Color moon_c = mix_col(th->text, th->accent, 0.10f);
    draw_circle(r, cx, cy, mrad, moon_c);
    draw_circle(r, cx - mrad / 2, cy - mrad / 3, mrad / 6, mix_col(moon_c, th->muted, 0.3f));
    draw_circle(r, cx + mrad / 2, cy + mrad / 4, mrad / 8, mix_col(moon_c, th->muted, 0.25f));

    int ex = mrad / 3, ey = cy - mrad / 8;
    int awake = (playing && loud > 0.30f);
    if (awake) {
        int er = mrad / 6; if (er < 4) er = 4;
        int look = (int)(sin(t * 1.8) * (double)(er / 2));
        draw_circle(r, cx - ex, ey, er, th->bg);
        draw_circle(r, cx + ex, ey, er, th->bg);
        draw_circle(r, cx - ex + look, ey, er / 2, th->accent);
        draw_circle(r, cx + ex + look, ey, er / 2, th->accent);
        draw_circle(r, cx, cy + mrad / 3, 3 + (int)(loud * 5.0f), th->bg);
    } else {
        draw_line_w(r, cx - ex - 6, ey, cx - ex + 6, ey + 2, 2, th->bg);
        draw_line_w(r, cx + ex - 6, ey, cx + ex + 6, ey + 2, 2, th->bg);
        draw_hline(r, cx - 5, cy + mrad / 3, 10, th->bg);
    }
    for (int c = 0; c < 4; ++c) {
        int cw = w / 5 + (c % 2) * 24;
        int ch = h / 8;
        float drift = fmodf((float)t * (14.0f + (float)c * 5.0f) + (float)c * (float)w * 0.28f,
                            (float)(w + cw)) - (float)cw;
        int clx = x + (int)drift;
        int cly = y + h - ch - 6 - (c % 2) * (ch / 2);
        SDL_Color cc = (c % 2 == 0) ? th->surface : mix_col(th->surface, th->border, 0.5f);
        draw_rrect(r, clx, cly, cw, ch, ch / 2, cc);
        draw_circle(r, clx + cw / 3, cly, ch / 2, cc);
        draw_circle(r, clx + (cw * 2) / 3, cly + 2, (ch * 2) / 5, cc);
    }
}

void media_viz_render_fun(SDL_Renderer *r, int x, int y, int w, int h,
                          int style, int playing, double t,
                          const float *lv, const float *hd,
                          float loud, float beat, const theme_t *th) {
    if (!r || !lv || !hd || !th) return;
    switch (style) {
        case VIZ_LANTERNS: viz_lanterns(r, x, y, w, h, playing, t, lv, hd, th); break;
        case VIZ_MOON:     viz_moon(r, x, y, w, h, playing, t, loud, beat, th); break;
        default: break;
    }
}
