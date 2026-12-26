/* SPDX-License-Identifier: AGPL-3.0-only */
/* Home, console ui: the now-playing hero card (a loaded song / video) with
 * its keys, and the cover lean shared with the continue card. Layout and
 * focus: home_console.c. */
#include "domains/home/home_priv.h"
#include "domains/media/media_session.h"
#include "core/fun.h"
#include "core/kb.h"
#include "core/sprite.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

enum { HB_PREV, HB_PLAY, HB_NEXT, HB_STOP, HB_OPEN };
int g_home_hbtn = HB_PLAY;
#define g_hbtn g_home_hbtn

void home_hero_press(app_ctx_t *ctx, int b) {
    int vid = media_session_video_active();
    switch (b) {
    case HB_PREV: if (vid) media_session_seek(-10); else media_session_cmd("PREV"); break;
    case HB_NEXT: if (vid) media_session_seek(+10); else media_session_cmd("NEXT"); break;
    case HB_PLAY: media_session_toggle_active(); break;
    case HB_STOP: media_stop_active(); g_hbtn = HB_PLAY; break;
    default:      home_open_player(ctx); break;
    }
}

/* Cover lean: -3 deg, focused -5 deg at 103 %. Two baked poses and no
 * in-between tween: rotating the cover every frame cost ~10 ms a frame on
 * the device (the spec allows the final pose without the spring). */
float home_lean(int foc, float *scale) {
    *scale = foc ? 1.03f : 1.0f;
    return foc ? -5.0f : -3.0f;
}

static void fmt_time(char *b, size_t n, int s) { if (s < 0) s = 0; snprintf(b, n, "%d:%02d", s / 60, s % 60); }

/* The playing video's picture: its recent-activity entry (same title, else the
 * newest video) through recents_art: poster or the frame where it stopped. */
static SDL_Texture *video_art(SDL_Renderer *r) {
    int n = 0;
    const recent_item_t *it = recents_list(&n), *pick = NULL;
    const char *t = media_session_now_title();
    for (int i = 0; i < n; ++i) {
        if (it[i].cat != REC_VIDEO) continue;
        if (!pick) pick = &it[i];
        if (t && strcmp(it[i].title, t) == 0) { pick = &it[i]; break; }
    }
    return pick ? recents_art(r, pick) : NULL;
}

/* The loaded song / video as the hero card (A opens the player). */
void home_draw_hero(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, int w, int h, int foc) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    SDL_Color fg = kb_row_fg(th, 0), mu = kb_row_muted(th, 0);   /* no plate: the keys carry focus */
    int vid = media_session_cur_video(), playing = media_session_now_playing();
    const music_status_t *ms = media_session_status();
    int pos = vid ? media_prefs_get()->video_pos_sec : ms->pos_sec, dur = vid ? media_video_dur(-1) : ms->dur_sec;
    int pic = h - 44 > 300 ? 300 : h - 44, py = y + (h - pic) / 2;
    SDL_Texture *art = vid ? video_art(r) : media_art_now(r, MEDIA_ART_BIG);
    float sc = 1.0f, deg = home_lean(kb_row_focused(foc), &sc);
    if (art) fun_cover(r, art, x + 26, py, pic, deg, sc);
    else {
        draw_rrect(r, x + 26, py, pic, pic, 18, fun_fam(th, vid ? FAM_RED : FAM_YELLOW)->deep);
        sprite_appicon_colors_t ac = sprite_appicon_theme(th);
        int ap = pic * 46 / 100;
        sprite_appicon(r, vid ? APPICON_VIDEO : APPICON_MUSIC, ap, x + 26 + (pic - ap) / 2, py + (pic - ap) / 2, &ac);
    }
    char meta[96], sub[160], a[16], b[16];
    snprintf(meta, sizeof(meta), "%s \xC2\xB7 %s", playing ? "Now playing" : media_session_now_stopped() ? "Stopped" : "Paused", vid ? "Video" : "Music");
    if (media_remote_on()) media_remote_words(meta, sizeof(meta));
    fmt_time(a, sizeof(a), pos);
    fmt_time(b, sizeof(b), dur);
    snprintf(sub, sizeof(sub), "%.80s \xC2\xB7 %s of %s", vid ? "Video" : (ms->artist[0] ? ms->artist : "Unknown artist"), a, b);
    int tx = x + 26 + pic + 32, tw = x + w - 24 - tx, kh = ui_console() ? 64 : 56, ky = py + pic - kh - 4;
    int ty = py + 8;
    font_draw_ellipsis(f, r, meta, tx, kb_ty(ty + 12, m->meta_px), tw, m->meta_px, FONT_MEDIUM, mu);
    font_draw_ellipsis(f, r, media_session_now_title(), tx, kb_ty(ty + 56, m->heading_px), tw, m->heading_px, FONT_SEMIBOLD, fg);
    font_draw_ellipsis(f, r, sub, tx, kb_ty(ty + 100, m->secondary_px), tw, m->secondary_px, FONT_MEDIUM, mu);
    kb_bar(r, tx, ty + 132, tw, 14, dur > 0 ? (double)pos / dur : 0.0, fun_fam(th, FAM_YELLOW)->deep, th->play);
    /* keys: prev · play/pause (wide, yellow) · next · stop · open; focus only while the card has it */
    int gap = 12, unit = (tw - 10 - 4 * gap) / 6, kx = tx + 5;
    for (int i = 0; i < HOME_HB_COUNT; ++i) {
        int kw = i == HB_PLAY ? 2 * unit : unit, on = foc && g_hbtn == i, cx = kx + kw / 2, cyk = ky + kh / 2;
        SDL_Color lc = kb_key(r, th, kx, ky, kw, kh, i == HB_PLAY ? KEY_PLAY : KEY_ALPHA, on);
        if (i == HB_PREV) sprite_glyph(r, vid ? GLYPH_REW : GLYPH_PREV, 28, cx, cyk, lc);
        else if (i == HB_NEXT) sprite_glyph(r, vid ? GLYPH_FF : GLYPH_NEXT, 28, cx, cyk, lc);
        else if (i == HB_PLAY) sprite_glyph(r, playing ? GLYPH_PAUSE : GLYPH_PLAY, 32, cx, cyk, lc);
        else if (i == HB_STOP) draw_rrect(r, cx - 11, cyk - 11, 22, 22, 4, lc);
        else font_draw_center(f, r, "Open", cx, kb_ty(cyk, m->meta_px), m->meta_px, FONT_SEMIBOLD, lc);
        kx += kw + gap;
    }
}

