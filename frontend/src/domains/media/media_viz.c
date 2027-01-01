/* SPDX-License-Identifier: AGPL-3.0-only */
#include <SDL.h>
#include <math.h>
#include <stdint.h>
#include "core/draw.h"
#include "core/theme.h"
#include "domains/media/media_screen.h"
#include "domains/media/media_session.h"
#include "domains/media/media_sheets.h"
#include "domains/media/media_dots.h"
#include "core/ui.h"
#include "viz_shm.h"   /* pocket-musicd: real spectrum of what is playing */

#define VIZ_BANDS 40

void media_viz_render_fun(SDL_Renderer *r, int x, int y, int w, int h,
                          int style, int playing, double t,
                          const float *lv, const float *hd,
                          float loud, float beat, const theme_t *th);

static float    viz_levels[VIZ_BANDS], viz_holds[VIZ_BANDS], viz_slow[VIZ_BANDS];
static float    viz_beat = 0.0f, viz_loud = 0.0f;
static uint32_t viz_last_ms = 0;
static double   viz_time = 0.0;
static int      viz_inited = 0;
static uint32_t viz_drawn_ms = 0;   /* last frame a visualiser was drawn (frame cap) */

/* 30 fps is plenty for these shapes and halves the render + blit cost of a
 * full-screen visualiser (the loop treats a visible one as busy). */
int media_viz_frame_ms(void) { return viz_drawn_ms && SDL_GetTicks() - viz_drawn_ms < 100 ? 33 : 0; }

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static SDL_Color mix_color(SDL_Color a, SDL_Color b, float t) {
    t = clampf(t, 0.0f, 1.0f);
    SDL_Color c = {
        (uint8_t)((float)a.r + ((float)b.r - (float)a.r) * t + 0.5f),
        (uint8_t)((float)a.g + ((float)b.g - (float)a.g) * t + 0.5f),
        (uint8_t)((float)a.b + ((float)b.b - (float)a.b) * t + 0.5f), 255
    };
    return c;
}

static void draw_thick_line(SDL_Renderer *r, int x0, int y0, int x1, int y1, int thick, SDL_Color c) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    int dx = abs(x1 - x0), dy = abs(y1 - y0), half = thick / 2;
    for (int k = -half; k <= half; ++k) {
        if (dx >= dy) SDL_RenderDrawLine(r, x0, y0 + k, x1, y1 + k);
        else          SDL_RenderDrawLine(r, x0 + k, y0, x1 + k, y1);
    }
}

static void draw_circle_fill(SDL_Renderer *r, int cx, int cy, int rad, SDL_Color c) {
    if (rad <= 0) return;
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    for (int dy = -rad; dy <= rad; ++dy) {
        int dx = (int)sqrt((double)(rad * rad - dy * dy) + 0.25);
        SDL_RenderDrawLine(r, cx - dx, cy + dy, cx + dx, cy + dy);
    }
}

static float viz_step(int playing) {
    uint32_t now = SDL_GetTicks();
    if (!viz_inited) {
        viz_last_ms = now;
        for (int i = 0; i < VIZ_BANDS; ++i) {
            viz_levels[i] = 0.10f; viz_holds[i] = 0.12f; viz_slow[i] = 0.10f;
        }
        viz_inited = 1;
    }
    float dt = clampf((float)(now - viz_last_ms) / 1000.0f, 0.001f, 0.05f);
    viz_last_ms = now;
    viz_time += playing ? (double)dt : (double)dt * 0.25;
    float sum = 0.0f;
    float spec[VIZ_SHM_BANDS], rms = 0.0f;
    if (playing && viz_shm_read(spec, &rms)) {
        /* Real levels from the daemon (auto-levelled 0..1). The beat follows bass
         * onsets: bass energy above its own slow average. */
        static float bass_avg;
        float bass = (spec[0] + spec[1] + spec[2] + spec[3] + spec[4] + spec[5]) / 6.0f;
        float onset = clampf((bass - bass_avg) * 3.2f, 0.0f, 1.0f);
        bass_avg += (bass - bass_avg) * fminf(1.0f, dt * 2.5f);
        viz_beat += (onset - viz_beat) * fminf(1.0f, dt * (onset > viz_beat ? 30.0f : 6.0f));
        for (int i = 0; i < VIZ_BANDS; ++i) {
            float tgt = clampf(spec[i] * 0.96f, 0.03f, 0.98f);
            viz_levels[i] += (tgt - viz_levels[i]) * fminf(1.0f, dt * (tgt > viz_levels[i] ? 28.0f : 9.0f));
            viz_holds[i]   = (viz_levels[i] >= viz_holds[i]) ? viz_levels[i]
                             : fmaxf(viz_levels[i], viz_holds[i] - dt * 0.42f);
            viz_slow[i]   += (viz_levels[i] - viz_slow[i]) * fminf(1.0f, dt * 3.2f);
            sum += viz_levels[i];
        }
    } else {
        viz_beat += (0.0f - viz_beat) * fminf(1.0f, dt * 5.0f);
        for (int i = 0; i < VIZ_BANDS; ++i) {
            float tgt = 0.07f + 0.06f * (0.5f + 0.5f * (float)sin(viz_time * 1.6 + i * 0.26));
            viz_levels[i] += (tgt - viz_levels[i]) * fminf(1.0f, dt * 4.5f);
            viz_holds[i]   = fmaxf(viz_levels[i], viz_holds[i] - dt * 0.35f);
            viz_slow[i]   += (viz_levels[i] - viz_slow[i]) * fminf(1.0f, dt * 3.0f);
            sum += viz_levels[i];
        }
    }
    viz_loud = sum / (float)VIZ_BANDS;
    return dt;
}

static float sample_band(const float *arr, float u) {
    float f = clampf(u, 0.0f, 1.0f) * (float)(VIZ_BANDS - 1);
    int i0 = (int)f, i1 = (i0 + 1 < VIZ_BANDS) ? (i0 + 1) : i0;
    return arr[i0] + (arr[i1] - arr[i0]) * (f - (float)i0);
}

/* 0. VIZ_PEAKS: 24 spectrum bars + smooth falling held peak caps */
static void viz_peaks(SDL_Renderer *r, int x, int y, int w, int h, const theme_t *th) {
    const int n = 24;
    int gap = w > 300 ? 4 : 2, bw = (w - gap * (n - 1)) / n;
    if (bw < 3) bw = 3;
    int sx = x + (w - (bw * n + gap * (n - 1))) / 2;
    SDL_Color track = mix_color(th->bg, th->surface, 0.45f);
    for (int i = 0; i < n; ++i) {
        int b = (i * (VIZ_BANDS - 1)) / (n - 1), bx = sx + i * (bw + gap);
        int bh = (int)(viz_levels[b] * (float)(h - 6));
        int py = y + h - (int)(viz_holds[b] * (float)(h - 6));
        draw_rect(r, bx, y, bw, h, track);
        draw_rect(r, bx, y + h - bh, bw, bh, mix_color(th->accent, th->text, viz_levels[b] * 0.22f));
        draw_rect(r, bx, py - 3, bw, 3, th->text);
    }
}

/* 1. VIZ_HORIZON: Layered mountain/horizon frequency skyline */
static void viz_horizon(SDL_Renderer *r, int x, int y, int w, int h, const theme_t *th) {
    draw_circle_fill(r, x + w / 2, y + h / 3, h / 5, mix_color(th->bg, th->accent, 0.16f + viz_beat * 0.14f));
    SDL_Color bf = mix_color(th->bg, th->muted, 0.25f), ff = mix_color(th->bg, th->accent, 0.42f);
    int pb = y + h, pm = y + h, pf = y + h;
    for (int dx = 0; dx < w; ++dx) {
        float u = (w > 1) ? (float)dx / (float)(w - 1) : 0.0f;
        int yb = y + h - 4 - (int)(sample_band(viz_slow, u) * (float)(h * 0.78f));
        int ym = y + h - 4 - (int)(sample_band(viz_holds, u) * (float)(h * 0.64f));
        int yf = y + h - 4 - (int)(sample_band(viz_levels, u) * (float)(h * 0.56f));
        draw_rect(r, x + dx, yb, 1, y + h - yb, bf);
        draw_rect(r, x + dx, ym, 1, y + h - ym, th->surface);
        draw_rect(r, x + dx, yf, 1, y + h - yf, ff);
        if (dx > 0) {
            SDL_SetRenderDrawColor(r, th->muted.r, th->muted.g, th->muted.b, 255);
            SDL_RenderDrawLine(r, x + dx - 1, pb, x + dx, yb);
            SDL_SetRenderDrawColor(r, th->border.r, th->border.g, th->border.b, 255);
            SDL_RenderDrawLine(r, x + dx - 1, pm, x + dx, ym);
            draw_thick_line(r, x + dx - 1, pf, x + dx, yf, 2, th->accent);
        }
        pb = yb; pm = ym; pf = yf;
    }
}

/* 2. VIZ_GRID: 3D perspective scrolling terrain mesh (10 rows x 16 bands) */
static void viz_grid(SDL_Renderer *r, int x, int y, int w, int h,
                     float dt, int playing, const theme_t *th) {
    enum { ROWS = 10, COLS = 16 };
    static float hist[ROWS][COLS], scroll = 0.0f;
    static int seeded = 0;
    if (!seeded) {
        for (int rw = 0; rw < ROWS; ++rw)
            for (int c = 0; c < COLS; ++c) hist[rw][c] = 0.1f;
        seeded = 1;
    }
    scroll += dt * (playing ? 7.0f : 1.6f);
    while (scroll >= 1.0f) {
        scroll -= 1.0f;
        for (int rw = ROWS - 1; rw > 0; --rw)
            for (int c = 0; c < COLS; ++c) hist[rw][c] = hist[rw - 1][c];
        for (int c = 0; c < COLS; ++c) hist[0][c] = viz_levels[(c * (VIZ_BANDS - 1)) / (COLS - 1)];
    }
    int px[ROWS][COLS], py[ROWS][COLS];
    float vx = (float)x + (float)w * 0.5f, vy = (float)y + (float)h * 0.16f;
    for (int rw = 0; rw < ROWS; ++rw) {
        float persp = 1.0f / (0.65f + ((float)rw + scroll) * 0.26f);
        for (int c = 0; c < COLS; ++c) {
            float nx = ((float)c / (float)(COLS - 1) - 0.5f) * 2.0f;
            float amp = hist[rw][c] * (float)h * 0.34f;
            px[rw][c] = (int)(vx + nx * (float)w * 0.62f * persp);
            py[rw][c] = (int)(vy + (float)h * 0.66f * persp - amp * persp);
        }
    }
    for (int rw = ROWS - 1; rw >= 0; --rw) {
        SDL_Color lc = mix_color(th->border, th->accent,
                                 (1.0f - (float)rw / (float)(ROWS - 1)) * (0.65f + 0.35f * viz_beat));
        SDL_SetRenderDrawColor(r, lc.r, lc.g, lc.b, 255);
        for (int c = 0; c < COLS; ++c) {
            if (c + 1 < COLS) SDL_RenderDrawLine(r, px[rw][c], py[rw][c], px[rw][c + 1], py[rw][c + 1]);
            if (rw + 1 < ROWS) SDL_RenderDrawLine(r, px[rw][c], py[rw][c], px[rw + 1][c], py[rw + 1][c]);
        }
    }
}

void media_viz_render(SDL_Renderer *r, int x, int y, int w, int h,
                      int style, int playing, const theme_t *th) {
    if (!r || !th || w < 16 || h < 16) return;
    viz_drawn_ms = SDL_GetTicks();
    if (!viz_drawn_ms) viz_drawn_ms = 1;
    float dt = viz_step(playing);
    if (ui_dots()) { md_viz(r, (SDL_Rect){x, y, w, h}, style, viz_time, viz_levels, viz_holds, viz_slow, viz_loud, viz_beat, th); return; }
    /* Keybed: every visualiser lives in a display window (dark in all themes),
     * so it draws with the display palette; yellow = playback accent. */
    theme_t dt_th = *th;
    dt_th.bg = th->display_bg;          dt_th.surface = th->display_line;
    dt_th.border = th->display_line;    dt_th.text = th->display_ink;
    dt_th.muted = th->display_muted;    dt_th.accent = th->display_yellow;
    dt_th.ok = th->accent;              dt_th.accent_ink = th->display_yellow;
    th = &dt_th;
    draw_rrect(r, x, y, w, h, 18, th->bg);
    SDL_Rect old; SDL_bool had = SDL_RenderIsClipEnabled(r);
    SDL_RenderGetClipRect(r, &old);
    SDL_Rect clip = {x + 6, y + 6, w - 12, h - 12};
    if (had) SDL_IntersectRect(&old, &clip, &clip);
    SDL_RenderSetClipRect(r, &clip);
    int px = x + 10, py = y + 10, pw = w - 20, ph = h - 20;
    if (pw >= 12 && ph >= 12) {
        switch (style) {
            case VIZ_PEAKS:     viz_peaks(r, px, py, pw, ph, th); break;
            case VIZ_HORIZON:   viz_horizon(r, px, py, pw, ph, th); break;
            case VIZ_GRID:      viz_grid(r, px, py, pw, ph, dt, playing, th); break;
            default:
                media_viz_render_fun(r, px, py, pw, ph, style, playing, viz_time,
                                     viz_levels, viz_holds, viz_loud, viz_beat, th);
                break;
        }
    }
    if (had) SDL_RenderSetClipRect(r, &old); else SDL_RenderSetClipRect(r, NULL);
}
