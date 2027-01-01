/* SPDX-License-Identifier: AGPL-3.0-only */
/* Lock screen now-playing card (docs/ux/03-system-flows-and-states.md §3.2):
 * one tonal card, the cover left; title, artist, a slim progress line and the
 * transport keys right: L1 prev, A play / pause (wide, yellow; B unlocks), R1
 * next, each with its key chip. Songs only: a video item keeps the plain lock
 * screen. The keys act without unlocking (lock_screen.c). The card changes
 * once a second at most (main.c ticks the locked loop at 1 fps, lock_draw.c
 * skips unchanged frames); paused is a static frame. The cover is scaled once
 * into its own texture per song, never per frame. */
#include "shell/shell_dots.h"
#include "core/draw.h"
#include "core/kb.h"
#include "core/sprite.h"
#include "core/ui.h"
#include "core/kb_form.h"
#include "domains/media/media_session.h"

#include <stdio.h>
#include <string.h>

#define CARD_X  112
#define CARD_W  800

static SDL_Texture *g_tex, *g_src;   /* scaled cover, and the art texture it came from */
static char         g_key[272];      /* title + artist + size it was made for */

/* Card metrics per interface. */
typedef struct { int h, pad, art, gap, kh, side, tp, sp, mp, ty, ay, py, unused, rad; } card_m_t;
static card_m_t cm(void) {
    if (ui_console()) return (card_m_t){280, 28, 224, 32, 72, 120, 32, 24, 20, 56, 100, 146, 0, 32};
    return (card_m_t){252, 26, 200, 30, 58, 112, 26, 18, 16, 52, 88, 134, 0, 28};
}

int lock_music_on(void) { return media_session_has_track() && !media_session_cur_video(); }

const char *lock_music_step(int d) {
    const music_status_t *ms = media_session_status();
    const media_player_prefs_t *pr = media_prefs_get();
    /* Repeat off: the daemon refuses NEXT on the last song (as media_screen.c says it). */
    if (d > 0 && pr->repeat == REPEAT_OFF && !pr->shuffle && ms->index + 1 >= ms->count) return "Last song";
    media_session_cmd(d > 0 ? "NEXT" : "PREV");
    return NULL;
}

void lock_music_shutdown(void) {
    if (g_tex) SDL_DestroyTexture(g_tex);
    g_tex = g_src = NULL;
    g_key[0] = '\0';
}

/* The cover at sz px, cached per song (key) and source texture; NULL while it
 * loads or when the song has none. */
static SDL_Texture *cover(SDL_Renderer *r, const music_status_t *ms, int sz) {
    SDL_Texture *src = media_art_now(r, MEDIA_ART_BIG);
    if (!src) return NULL;
    char key[sizeof(g_key)];
    snprintf(key, sizeof(key), "%.127s|%.127s|%d", ms->title, ms->artist, sz);
    if (g_tex && src == g_src && strcmp(key, g_key) == 0) return g_tex;
    lock_music_shutdown();
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, sz, sz);
    if (!t) return NULL;
    SDL_Texture *prev = SDL_GetRenderTarget(r);
    SDL_SetRenderTarget(r, t);
    SDL_RenderCopy(r, src, NULL, NULL);   /* the one scale: 320 -> sz */
    SDL_SetRenderTarget(r, prev);
    g_tex = t;
    g_src = src;
    snprintf(g_key, sizeof(g_key), "%s", key);
    return g_tex;
}

SDL_Texture *lock_music_cover(SDL_Renderer *r, int sz) { return cover(r, media_session_status(), sz); }

static void mmss(char *out, size_t cap, int s) {
    if (s < 0) s = 0;
    snprintf(out, cap, "%d:%02d", s / 60, s % 60);
}

/* One transport key: chip, glyph and (optional) label centred as a group. */
static void key(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h,
                kb_key_style_t st, const char *chip, int glyph, const char *label, int gp, int px) {
    font_ctx_t *f = ctx->font;
    SDL_Color lc = kb_key(r, th, x, y, w, h, st, 0);
    int cw = kb_keychip(NULL, f, th, 0, 0, chip), lw = label ? font_measure(f, label, px, FONT_MEDIUM) + 10 : 0;
    int gx = x + (w - (cw + 12 + gp + lw)) / 2, cy = y + h / 2;
    kb_keychip_on(r, f, th, gx, cy - ui_m()->keycap_h / 2, chip, st);
    sprite_glyph(r, glyph, gp, gx + cw + 12 + gp / 2, cy, lc);
    if (label) font_draw(f, r, label, gx + cw + 12 + gp + 10, kb_ty(cy, px), px, FONT_MEDIUM, lc);
}

/* The card: one tonal surface, cover left; title, artist, a slim progress
 * line and the three transport keys right. No outline, no inner box. */
void lock_music_draw(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th, int y) {
    font_ctx_t *f = ctx->font;
    const ui_metrics_t *m = ui_m();
    const music_status_t *ms = media_session_status();
    card_m_t c = cm();
    int x = CARD_X, w = CARD_W;
    draw_rrect(r, x, y, w, c.h, c.rad, th->surface);

    int ax = x + c.pad, ay = y + c.pad, s = c.art;
    SDL_Texture *art = cover(r, ms, s);
    if (art) {
        SDL_Rect dst = {ax, ay, s, s};
        SDL_RenderCopy(r, art, NULL, &dst);
        draw_ring(r, ax - 8, ay - 8, s + 16, s + 16, 26, 8, th->surface);   /* round corners */
    } else {
        draw_rrect(r, ax, ay, s, s, 18, th->surface_2);
        sprite_icon(r, ICON_MUSIC, 36, ax + s / 2, ay + s / 2, th->muted);
    }

    int tx = ax + s + c.gap, rx = x + w - c.pad - 2, tw = rx - tx;
    font_draw_ellipsis(f, r, ms->title, tx, kb_ty(y + c.ty, c.tp), tw, c.tp, FONT_SEMIBOLD, th->text);
    char away[96];   /* a browser plays: where, instead of who */
    font_draw_ellipsis(f, r, media_remote_on() ? media_remote_words(away, sizeof(away)) : ms->artist[0] ? ms->artist : "Unknown artist", tx, kb_ty(y + c.ay, c.sp), tw, c.sp,
                       FONT_MEDIUM, th->muted);

    /* Slim progress line between the times, one row: whole seconds only, so it
     * moves once a second at most. */
    int cy = y + c.py, dur = ms->dur_sec, pos = ms->pos_sec < 0 ? 0 : ms->pos_sec, ty = kb_ty(cy, c.mp);
    char t0[16], t1[16];
    mmss(t0, sizeof(t0), pos);
    mmss(t1, sizeof(t1), dur);
    int lw = font_draw_tnum(f, r, t0, tx, ty, c.mp, FONT_MEDIUM, th->muted) + 16;
    int rw = dur > 0 ? font_draw_tnum_right(f, r, t1, rx, ty, c.mp, FONT_MEDIUM, th->muted) + 16 : 0;
    int bx = tx + lw, bw = tw - lw - rw;
    double frac = dur > 0 ? (double)(pos > dur ? dur : pos) / dur : 0.0;
    int fw = (int)(bw * frac);
    draw_rrect(r, bx, cy - 3, bw, 6, 3, th->surface_2);
    if (fw > 0) draw_rrect(r, bx, cy - 3, fw < 6 ? 6 : fw, 6, 3, th->text);

    int ky = y + c.h - c.pad - c.kh, play = ms->playing, mid = tw - 2 * c.side - 24;
    int gp = m->console ? 30 : 26, lp = ui_value_px();
    key(ctx, r, th, tx, ky, c.side, c.kh, KEY_MOD, "L1", GLYPH_PREV, NULL, gp, lp);
    key(ctx, r, th, tx + c.side + 12, ky, mid, c.kh, KEY_PLAY, "A", play ? GLYPH_PAUSE : GLYPH_PLAY,
        play ? "Pause" : "Play", gp, lp);
    key(ctx, r, th, rx - c.side, ky, c.side, c.kh, KEY_MOD, "R1", GLYPH_NEXT, NULL, gp, lp);
}

int lock_music_h(void) { return cm().h; }
