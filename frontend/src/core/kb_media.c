/* SPDX-License-Identifier: AGPL-3.0-only */
/* Keybed kit: progress, scrub, waveform, battery (see core/kb.h). */
#include "core/kb.h"
#include "core/sprite.h"

#include <math.h>

static double clamp01(double v) { return !(v > 0.0) ? 0.0 : (v > 1.0 ? 1.0 : v); }  /* NaN -> 0 */

void kb_progress(SDL_Renderer *r, const theme_t *th, int x, int y, int w, double frac) {
    int pl = kb_on_plate(x, y, w, 10);
    SDL_Color tr = th->inv_muted;
    tr.a = 90;
    draw_rrect(r, x, y, w, 10, 5, pl ? tr : th->track);
    int fw = (int)(w * clamp01(frac) + 0.5);
    if (fw > 0) draw_rrect(r, x, y, fw < 10 ? 10 : fw, 10, 5, pl ? th->inv_fg : th->text);
}

void kb_slider(SDL_Renderer *r, const theme_t *th, int x, int y, int w, double frac) {
    kb_progress(r, th, x, y, w, frac);
    draw_disc(r, x + (int)(w * clamp01(frac) + 0.5), y + 5, 22, kb_on_plate(x, y, w, 10) ? th->inv_fg : th->text);
}

void kb_scrub(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w,
              double frac, const char *const *labels, int n_labels) {
    int px = x + (int)(w * clamp01(frac) + 0.5);
    draw_rrect(r, x, y + 4, w, 12, 6, th->track);
    if (px - x > 0) draw_rrect(r, x, y + 4, px - x < 12 ? 12 : px - x, 12, 6, th->text);
    for (int i = 0; labels && i < n_labels; ++i) {
        if (!labels[i]) continue;
        int lx = (n_labels > 1) ? x + (w * i) / (n_labels - 1) : x;
        int ty = kb_ty(y + 37, 16);
        if (i == 0) font_draw_tnum(f, r, labels[i], lx, ty, 16, FONT_MEDIUM, th->muted);
        else if (i == n_labels - 1) font_draw_tnum_right(f, r, labels[i], lx, ty, 16, FONT_MEDIUM, th->muted);
        else {
            int lw = font_measure_tnum(f, labels[i], 16, FONT_MEDIUM);
            font_draw_tnum(f, r, labels[i], lx - lw / 2, ty, 16, FONT_MEDIUM, th->muted);
        }
    }
    draw_disc(r, px, y + 10, 32, th->bg);
    draw_disc(r, px, y + 10, 26, th->play);
}

int kb_waveform(SDL_Renderer *r, const theme_t *th, int x, int y, int h,
                const Uint8 *peaks, int n, int bar_w, int gap, double frac) {
    if (!peaks || n <= 0 || bar_w <= 0) return 0;
    int head = (int)(n * clamp01(frac) + 0.5);
    for (int c = 0; c < n; ++c) {
        int bh = (peaks[c] * h) / 255;
        if (bh < 6) bh = 6;
        SDL_Color col = th->display_muted;
        if (c == head) { col = th->display_yellow; bh = h; }
        else if (c < head) col = th->display_ink;
        draw_rrect(r, x + c * (bar_w + gap), y + (h - bh) / 2, bar_w, bh, bar_w / 2, col);
    }
    return n * (bar_w + gap) - gap;
}

void kb_wave_synth(Uint8 *out, int n, unsigned seed) {
    for (int i = 0; i < n; ++i) {
        double c = (double)i + (double)(seed % 997u);
        double v = fabs(sin(c * 0.37)) * 0.5 + fabs(sin(c * 0.11 + 1.0)) * 0.35 + fabs(sin(c * 1.7)) * 0.15;
        int b = (int)(clamp01(v) * 255.0 + 0.5);
        out[i] = (Uint8)b;
    }
}

int kb_battery(SDL_Renderer *r, const theme_t *th, int x, int y, int pct, int charging, SDL_Color bg) {
    draw_ring(r, x, y, 36, KB_BATTERY_H, 5, 2, th->text);
    draw_rrect(r, x + 37, y + 5, 3, 8, 1, th->text);
    if (pct > 0) {
        int fw = (pct * 28 + 50) / 100;
        fw = fw < 4 ? 4 : (fw > 28 ? 28 : fw);
        draw_rrect(r, x + 4, y + 4, fw, 10, 2, (pct <= KB_BATTERY_LOW && !charging) ? th->danger_ink : th->text);
    }
    if (charging) {
        sprite_status(r, STATUS_BOLTCUT, 14, x + 11, y - 3, bg);
        sprite_status(r, STATUS_BOLT, 14, x + 11, y - 3, th->text);
    }
    return KB_BATTERY_W;
}
