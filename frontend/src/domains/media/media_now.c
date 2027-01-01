/* SPDX-License-Identifier: AGPL-3.0-only */
/* Music Now Playing (docs/ux/01-media-apps.md §2.2.1): the stage (cover, state,
 * title, artist, album) and under it the keys, the same as on Video Controls.
 * Nothing takes focus. Modern ui: a display window, the big time, the scrub
 * ruler, Keybed keys (media_deck.c). Console ui: a large cover, the words
 * beside it, the controller with the time (media_pad.c). */
#include "domains/media/media_ui.h"
#include "domains/media/media_dots.h"
#include "domains/media/media_session.h"
#include "core/ui.h"
#include "core/kb_form.h"

#include <stdio.h>
#include <string.h>

/* Small red plus (volume mark) 18 x 18. */
static void vol_mark(SDL_Renderer *r, int x, int y, SDL_Color c) {
    draw_rrect(r, x + 5, y, 8, 18, 2, c);
    draw_rrect(r, x, y + 5, 18, 8, 2, c);
}

/* What the stage says, the same words in both looks. */
typedef struct { char state[96], artist[130], album[130], pos[16], rest[40]; const char *title; double frac; int playing; } now_t;

static void now_text(now_t *n) {
    const music_status_t *ms = media_session_status();
    int cnt = 0; const music_track_t *tr = media_session_queue(&cnt);
    int total = ms->count > 0 ? ms->count : cnt, dur = ms->dur_sec, pos = ms->pos_sec < 0 ? 0 : ms->pos_sec;
    n->playing = ms->playing;
    n->title = ms->title[0] ? ms->title : "Untitled";
    snprintf(n->state, sizeof(n->state), "%s \xC2\xB7 %02d of %02d", ms->playing ? "Playing" : "Paused", ms->index + 1, total > 0 ? total : 1);
    if (media_remote_on()) media_remote_words(n->state, sizeof(n->state));   /* the deck has the count */
    const char *album = (ms->index >= 0 && ms->index < cnt) ? tr[ms->index].album : "";
    snprintf(n->artist, sizeof(n->artist), "%s", ms->artist[0] ? ms->artist : "Unknown artist");
    snprintf(n->album, sizeof(n->album), "%s", album);
    char t2[16], t3[16];
    media_fmt_time(pos, n->pos, sizeof(n->pos));
    if (dur > 0) { media_fmt_time(dur - pos, t2, sizeof(t2)); media_fmt_time(dur, t3, sizeof(t3)); }
    else { snprintf(t2, sizeof(t2), "--:--"); snprintf(t3, sizeof(t3), "--:--"); }
    snprintf(n->rest, sizeof(n->rest), "\xE2\x88\x92%s  /  %s", t2, t3);
    n->frac = dur > 0 ? (double)pos / (double)dur : 0.0;
    if (n->frac > 1.0) n->frac = 1.0;
}

static void modern(app_ctx_t *ctx, SDL_Renderer *r, const now_t *n) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const music_status_t *ms = media_session_status();
    const int sy = 84, sh = 392, cs = 344, cx = 56, cy = sy + (sh - cs) / 2;
    kb_display(r, th, 32, sy, 960, sh);
    SDL_Texture *art = media_art_now(r, MEDIA_ART_BIG);
    if (art) media_cover_tex(r, art, cx, cy, cs, th->display_bg);
    else if (media_art_loading()) draw_rrect(r, cx, cy, cs, cs, 10, th->track);
    else media_cover(r, cx, cy, cs, media_seed(ms->title), th->display_bg);

    const int tx = cx + cs + 32, rx = 964, tw = rx - tx;
    char buf[32];
    kb_marker(r, tx, cy + 3, 14, n->playing ? th->display_yellow : th->display_muted);
    int away = media_remote_on();
    if (away) font_draw_ellipsis(f, r, n->state, tx + 22, kb_ty(cy + 10, 16), tw - 160, 16, FONT_MEDIUM, th->display_ink);
    else font_draw_tnum(f, r, n->state, tx + 22, kb_ty(cy + 10, 16), 16, FONT_MEDIUM, th->display_muted);
    snprintf(buf, sizeof(buf), "%d", away ? ms->out_vol : media_mixer_get()->master_vol);   /* the Control Center knob's number */
    int vw = font_draw_tnum_right(f, r, buf, rx, kb_ty(cy + 10, 16), 16, FONT_MEDIUM, th->display_muted);
    vol_mark(r, rx - vw - 26, cy + 1, th->display_red);
    font_draw_right(f, r, "Volume", rx - vw - 36, kb_ty(cy + 10, 16), 16, FONT_MEDIUM, th->display_muted);

    int ty = cy + 44, lines = kb_wrap(r, f, n->title, tx, ty, tw, 36, 44, 2, FONT_SEMIBOLD, th->display_ink);
    ty += lines * 44 + 12;
    font_draw_ellipsis(f, r, n->artist, tx, ty, tw, 22, FONT_MEDIUM, th->display_ink);
    if (n->album[0]) font_draw_ellipsis(f, r, n->album, tx, ty + 32, tw, 18, FONT_REGULAR, th->display_muted);

    font_draw_tnum(f, r, n->pos, tx - 3, kb_ty(cy + cs - 22, 64), 64, FONT_SEMIBOLD, th->display_ink);
    font_draw_tnum_right(f, r, n->rest, rx, kb_ty(cy + cs - 10, 20), 20, FONT_REGULAR, th->display_muted);

    char lab[5][16]; const char *lp[5];
    media_ruler_labels(ms->dur_sec, lab);
    for (int i = 0; i < 5; ++i) lp[i] = lab[i];
    if (ms->dur_sec <= 0) lp[1] = lp[2] = lp[3] = NULL;
    media_scrub(r, f, th, 32, sy + sh + 14, 960, n->frac, lp, 5);
}

/* The cover with round corners, made once per song. */
static void cover(SDL_Renderer *r, int x, int y, int sz, unsigned seed) {
    static struct { SDL_Texture *tex, *src; SDL_Renderer *r; unsigned seed; int sz; } c;
    SDL_Texture *src = media_art_now(r, MEDIA_ART_BIG);
    if (!src && media_art_loading()) { draw_rrect(r, x, y, sz, sz, 22, (SDL_Color){46, 50, 66, 220}); return; }
    if (!c.tex || c.src != src || c.r != r || c.seed != seed || c.sz != sz) {
        if (c.tex && c.r == r) SDL_DestroyTexture(c.tex);
        c.tex = media_round_art(r, src, seed, sz, 22);
        c.src = src; c.r = r; c.seed = seed; c.sz = sz;
    }
    SDL_Rect dst = {x, y, sz, sz};
    if (c.tex) SDL_RenderCopy(r, c.tex, NULL, &dst);
}

/* The cover as large as it fits, the words beside it; the controller with the time is media_pad.c. */
static void console(app_ctx_t *ctx, SDL_Renderer *r, const now_t *n) {
    font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    const SDL_Color ink = {248, 248, 252, 255}, soft = {196, 200, 214, 255}, mut = {156, 161, 180, 255};
    const int cy = ui_content_top() + 8, cs = MEDIA_PAD_Y - 12 - cy, cx = 32, tx = cx + cs + 36, tw = SCREEN_W - 32 - tx;
    cover(r, cx, cy, cs, media_seed(media_session_status()->title));

    const char *st = media_remote_on() ? n->state : n->playing ? NULL : "Paused";   /* a browser plays: always said */
    const int lh = m->title_px * 118 / 100;
    int lines = kb_wrap(NULL, f, n->title, tx, 0, tw, m->title_px, lh, 3, FONT_BOLD, ink);
    int h = (st ? m->meta_px + 18 : 0) + lines * lh + 14 + m->secondary_px + (n->album[0] ? 12 + m->meta_px : 0), y = cy + (cs - h) / 2;
    if (st) { font_draw_ellipsis(f, r, st, tx, kb_ty(y + m->meta_px / 2, m->meta_px), tw, m->meta_px, FONT_SEMIBOLD, mut); y += m->meta_px + 18; }
    kb_wrap(r, f, n->title, tx, y, tw, m->title_px, lh, 3, FONT_BOLD, ink);
    y += lines * lh + 14;
    font_draw_ellipsis(f, r, n->artist, tx, kb_ty(y + m->secondary_px / 2, m->secondary_px), tw, m->secondary_px, FONT_SEMIBOLD, soft);
    y += m->secondary_px + 12;
    if (n->album[0]) font_draw_ellipsis(f, r, n->album, tx, kb_ty(y + m->meta_px / 2, m->meta_px), tw, m->meta_px, FONT_MEDIUM, mut);
}

void media_now_render(app_ctx_t *ctx, SDL_Renderer *r, const char *back) {
    if (ui_dots()) { md_now_render(ctx, r, back); return; }
    now_t n;
    now_text(&n);
    if (ui_console()) { console(ctx, r, &n); media_pad_render(ctx, r, 1, 0, back); }
    else { modern(ctx, r, &n); media_deck_render(ctx, r, 1); }
}
