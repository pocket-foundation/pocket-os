/* SPDX-License-Identifier: AGPL-3.0-only */
/* Music Now Playing (docs/ux/01-media-apps.md §2.2.1): the stage (cover, state,
 * title on up to two lines, artist, album, the big time) and under it the key
 * deck shared with Video Controls (media_deck.c). Nothing takes focus. Modern
 * ui: a display window, the scrub ruler, Keybed keys. Console ui: a glass card
 * with the progress line inside, at the console text sizes. */
#include "domains/media/media_ui.h"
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

static void console(app_ctx_t *ctx, SDL_Renderer *r, const now_t *n) {
    font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    const SDL_Color ink = {248, 248, 252, 255}, soft = {196, 200, 214, 235};
    const int bx = 32, bw = 960, by = ui_content_top() + 10, bh = media_deck_top() - 12 - by;

    draw_rrect(r, bx + 2, by + 10, bw - 4, bh, 34, (SDL_Color){0, 0, 0, 62});
    draw_rrect(r, bx, by, bw, bh, 32, (SDL_Color){22, 24, 34, 192});
    draw_ring(r, bx, by, bw, bh, 32, 2, (SDL_Color){255, 255, 255, 36});

    const int cs = bh - 64 < 368 ? bh - 64 : 368, cx = bx + 32, cy = by + (bh - cs) / 2;
    draw_rrect(r, cx + 2, cy + 8, cs - 4, cs, 24, (SDL_Color){0, 0, 0, 72});
    draw_rrect(r, cx, cy, cs, cs, 22, (SDL_Color){46, 50, 66, 220});
    SDL_Texture *art = media_art_now(r, MEDIA_ART_BIG);
    if (art) { SDL_Rect dst = {cx, cy, cs, cs}; SDL_RenderCopy(r, art, NULL, &dst); }
    else if (!media_art_loading()) media_cover(r, cx, cy, cs, media_seed(media_session_status()->title), (SDL_Color){46, 50, 66, 220});

    const int tx = cx + cs + 36, rx = bx + bw - 34, tw = rx - tx;
    const char *st = n->playing ? "Playing" : "Paused";
    int stw = font_measure(f, st, m->meta_px, FONT_SEMIBOLD) + 28;
    draw_rrect(r, tx, cy, stw, 36, 18, n->playing ? (SDL_Color){246, 246, 250, 236} : (SDL_Color){255, 255, 255, 34});
    font_draw_center(f, r, st, tx + stw / 2, kb_ty(cy + 18, m->meta_px), m->meta_px, FONT_SEMIBOLD,
                     n->playing ? (SDL_Color){24, 26, 36, 255} : (SDL_Color){220, 224, 236, 235});
    if (media_remote_on()) font_draw_ellipsis(f, r, media_session_status()->out_err ? n->state : strstr(n->state, " on ") + 1, tx + stw + 14,
                                              kb_ty(cy + 18, m->meta_px), tw - stw - 14, m->meta_px, FONT_MEDIUM, ink);
    else font_draw_tnum(f, r, strstr(n->state, "\xC2\xB7") + 3, tx + stw + 14, kb_ty(cy + 18, m->meta_px), m->meta_px, FONT_MEDIUM, soft);

    /* the bottom block first: the title gets the lines that are left above it */
    int by2 = cy + cs, tpy = by2 - m->display_px + 6, bar = tpy - 26;
    int lh = m->title_px + 8, ty = cy + 36 + 20, room = bar - 16 - (ty + m->secondary_px + 12 + m->meta_px + 14);
    int lines = kb_wrap(r, f, n->title, tx, ty, tw, m->title_px, lh, room >= 2 * lh ? 2 : 1, FONT_BOLD, ink);
    ty += lines * lh + 6;
    font_draw_ellipsis(f, r, n->artist, tx, ty, tw, m->secondary_px, FONT_SEMIBOLD, soft);
    if (n->album[0]) font_draw_ellipsis(f, r, n->album, tx, ty + m->secondary_px + 10, tw, m->meta_px, FONT_MEDIUM, soft);

    kb_bar(r, tx, bar, tw, 10, n->frac, (SDL_Color){255, 255, 255, 46}, (SDL_Color){248, 248, 252, 245});
    font_draw_tnum(f, r, n->pos, tx, kb_ty(by2 - m->display_px / 2 + 8, m->display_px), m->display_px, FONT_SEMIBOLD, ink);
    font_draw_tnum_right(f, r, n->rest, rx, kb_ty(by2 - m->meta_px / 2, m->meta_px), m->meta_px, FONT_MEDIUM, soft);
}

void media_now_render(app_ctx_t *ctx, SDL_Renderer *r) {
    now_t n;
    now_text(&n);
    if (ui_console()) console(ctx, r, &n); else modern(ctx, r, &n);
    media_deck_render(ctx, r, 1);
}
