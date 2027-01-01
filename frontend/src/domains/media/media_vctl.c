/* SPDX-License-Identifier: AGPL-3.0-only */
/* Video Controls (docs/ux/01-media-apps.md §3.2.2): the embedded libmpv
 * preview and the keys shared with Now Playing, "X fullscreen" among them.
 * Nothing takes focus. Modern ui: framed preview, a display window with title
 * and time, the scrub ruler, Keybed keys (media_deck.c). Console ui: the
 * preview over the controller with the time (media_pad.c). */
#include "domains/media/media_ui.h"
#include "domains/media/media_dots.h"
#include "domains/media/media_session.h"
#include "domains/media/video_player.h"
#include "core/sprite.h"
#include "core/ui.h"
#include "core/kb_form.h"

#include <stdio.h>

typedef struct { int playing, stopped, pos, dur; const char *title; char state[16], t1[24], t2[24], q[32], hint[72]; } vc_t;

static void vc_text(vc_t *v) {
    const media_player_prefs_t *pr = media_prefs_get();
    v->stopped = media_video_stopped();
    v->playing = !v->stopped && pr->video_playing;
    v->pos = v->stopped ? media_video_start_at() : pr->video_pos_sec;
    v->dur = media_video_dur(-1);
    if (v->pos < 0) v->pos = 0;
    if (v->dur > 0 && v->pos > v->dur) v->pos = v->dur;
    v->title = media_video_title(-1);
    if (!v->title || !v->title[0]) v->title = "Video";
    snprintf(v->state, sizeof(v->state), "%s", v->stopped ? "Stopped" : v->playing ? "Playing" : "Paused");
    media_fmt_clock(v->pos, v->t1, sizeof(v->t1));
    if (v->dur > 0) media_fmt_clock(v->dur, v->t2, sizeof(v->t2)); else snprintf(v->t2, sizeof(v->t2), "--:--:--");
    int nq = media_vq_count();
    if (nq > 1) snprintf(v->q, sizeof(v->q), "%02d of %02d", media_vq_index() + 1, nq);
    else snprintf(v->q, sizeof(v->q), "Single video");
    if (v->pos > 0) snprintf(v->hint, sizeof(v->hint), "Play resumes at %s", v->t1);
    else snprintf(v->hint, sizeof(v->hint), "Play starts from the beginning");
}

/* Modern ui: the picture (live frame, or the stopped card) and the X key on it. */
static void preview(app_ctx_t *ctx, SDL_Renderer *r, const vc_t *v, int x, int y, int w, int h) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int px = m->meta_px, kh = m->keycap_h;
    draw_rect(r, x, y, w, h, (SDL_Color){0, 0, 0, 255});
    if (video_player_active()) video_player_render(r, x + 2, y + 2, w - 4, h - 4);
    else {
        int tpx = 24, cx = x + w / 2, cy = y + h / 2, tmax = w - 128;
        sprite_icon(r, ICON_VIDEO, 36, cx, cy - (v->stopped ? 62 : 0), th->display_muted);
        if (v->stopped) {
            int tw = font_measure(f, v->title, tpx, FONT_SEMIBOLD); if (tw > tmax) tw = tmax;
            font_draw_ellipsis(f, r, v->title, cx - tw / 2, kb_ty(cy - 4, tpx), tmax, tpx, FONT_SEMIBOLD, th->display_ink);
            font_draw_tnum(f, r, v->hint, cx - font_measure_tnum(f, v->hint, px, FONT_MEDIUM) / 2, kb_ty(cy + tpx + 8, px), px,
                           FONT_MEDIUM, th->display_muted);
        }
    }
    /* round the frame: the outside corners in the case colour, then the 2 px edge */
    draw_ring(r, x - 8, y - 8, w + 16, h + 16, 22, 8, th->bg);
    draw_ring(r, x, y, w, h, 14, KB_PANEL_EDGE, th->control);
    const SDL_Color chip = {12, 14, 20, 224}, fg = {236, 238, 244, 255};
    int ch = kh + 8;
    /* the fullscreen key: visible, shows its button, takes no focus */
    int cw = kb_keychip(NULL, f, th, 0, 0, "X"), fw = cw + 10 + font_measure(f, "Fullscreen", px, FONT_SEMIBOLD) + 22;
    draw_rrect(r, x + w - 14 - fw, y + 14, fw, ch, ch / 2, chip);
    kb_keychip_on(r, f, th, x + w - 14 - fw + 4, y + 14 + (ch - kh) / 2, "X", KEY_MOD);
    font_draw(f, r, "Fullscreen", x + w - 14 - fw + 4 + cw + 10, kb_ty(y + 14 + ch / 2, px), px, FONT_SEMIBOLD, fg);
}

static void modern(app_ctx_t *ctx, SDL_Renderer *r, const vc_t *v) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const int sy = 84, sh = 392, pw = 696, ix = 32 + pw + 14, iw = 992 - ix, tx = ix + 18, tw = iw - 36;
    preview(ctx, r, v, 32, sy, pw, sh);
    kb_display(r, th, ix, sy, iw, sh);
    kb_marker(r, tx, sy + 23, 14, v->playing ? th->display_yellow : th->display_muted);
    font_draw(f, r, v->state, tx + 22, kb_ty(sy + 30, 16), 16, FONT_MEDIUM, th->display_muted);
    font_draw_tnum_right(f, r, v->q, tx + tw, kb_ty(sy + 30, 16), 16, FONT_MEDIUM, th->display_muted);
    kb_wrap(r, f, v->title, tx, sy + 58, tw, 24, 31, 5, FONT_SEMIBOLD, th->display_ink);
    int by = sy + sh - 20;
    char rest[32], c[24];
    if (v->dur > 0) { media_fmt_clock(v->dur - v->pos, c, sizeof(c)); snprintf(rest, sizeof(rest), "\xE2\x88\x92%s", c); }
    else snprintf(rest, sizeof(rest), "\xE2\x88\x92--:--:--");
    font_draw_tnum(f, r, v->t1, tx - 2, kb_ty(by - 74, 44), 44, FONT_SEMIBOLD, th->display_ink);
    font_draw_tnum(f, r, rest, tx, kb_ty(by - 34, 18), 18, FONT_REGULAR, th->display_muted);
    font_draw_tnum(f, r, v->t2, tx, kb_ty(by - 8, 18), 18, FONT_REGULAR, th->display_muted);
    font_draw_right(f, r, "Total", tx + tw, kb_ty(by - 8, 16), 16, FONT_REGULAR, th->display_muted);
    font_draw_right(f, r, "Left", tx + tw, kb_ty(by - 34, 16), 16, FONT_REGULAR, th->display_muted);

    char lab[5][16]; const char *lp[5];
    media_ruler_labels(v->dur, lab);
    for (int i = 0; i < 5; ++i) lp[i] = lab[i];
    if (v->dur <= 0) lp[1] = lp[2] = lp[3] = NULL;   /* unknown length: no fake ticks */
    media_scrub(r, f, th, 32, sy + sh + 14, 960, v->dur > 0 ? (double)v->pos / (double)v->dur : 0.0, lp, 5);
}

/* The picture as large as it fits; title and file type are in the top bar, the time is in media_pad.c. */
static void console(app_ctx_t *ctx, SDL_Renderer *r, const vc_t *v) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    const int y = ui_content_top() + 8, h = MEDIA_PAD_Y - 12 - y, w = h * 16 / 9, x = (SCREEN_W - w) / 2, cx = x + w / 2, cy = y + h / 2;
    draw_rect(r, x, y, w, h, v->stopped ? (SDL_Color){16, 19, 30, 255} : (SDL_Color){0, 0, 0, 255});
    if (video_player_active()) video_player_render(r, x, y, w, h);
    else sprite_icon(r, ICON_VIDEO, 56, cx, cy - (v->stopped ? 38 : 0), th->display_muted);
    if (v->stopped) {
        char t[64], c[16];
        media_fmt_short(v->pos, c, sizeof(c));
        if (v->pos > 0) snprintf(t, sizeof(t), "Stopped, continues at %s", c); else snprintf(t, sizeof(t), "Stopped");
        font_draw_tnum(f, r, t, cx - font_measure_tnum(f, t, m->secondary_px, FONT_SEMIBOLD) / 2, kb_ty(cy + 26, m->secondary_px),
                       m->secondary_px, FONT_SEMIBOLD, (SDL_Color){196, 200, 214, 255});
    } else if (!v->playing) {
        int pw = font_measure(f, v->state, m->meta_px, FONT_SEMIBOLD) + 34, ph = m->meta_px + 20;
        draw_rrect(r, x + 14, y + 14, pw, ph, ph / 2, (SDL_Color){12, 14, 20, 224});
        font_draw(f, r, v->state, x + 31, kb_ty(y + 14 + ph / 2, m->meta_px), m->meta_px, FONT_SEMIBOLD, (SDL_Color){236, 238, 244, 255});
    }
}

void media_vctl_render(app_ctx_t *ctx, SDL_Renderer *r, const char *back) {
    if (ui_dots()) { md_vctl_render(ctx, r, back); return; }
    vc_t v;
    vc_text(&v);
    if (ui_console()) { console(ctx, r, &v); media_pad_render(ctx, r, 0, 0, back); }
    else { modern(ctx, r, &v); media_deck_render(ctx, r, 0); }
}
