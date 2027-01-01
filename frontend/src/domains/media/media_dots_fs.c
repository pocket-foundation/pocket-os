/* SPDX-License-Identifier: AGPL-3.0-only */
/* Fullscreen in the new Console UI: a song with its cover, a visualiser or only the time, and a film with its two tiles
 * while the controls are shown. When they come and go is in media_screen.c. */
#include "domains/media/media_dots.h"
#include "domains/media/video_player.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

#define FOOT 704   /* the keys, where the hint bar is on other pages */

typedef struct { app_ctx_t *ctx; } hint_t;

static void hints(const dk_t *k, int ox, int oy, const void *key, void *u) {
    draw_rect(k->r, ox, FOOT + oy, SCREEN_W, SCREEN_H - FOOT, k->th->bg);
    shell_draw_hints(((hint_t *)u)->ctx, k->r, 16 + ox, HINTS_Y + oy, SCREEN_W - 16 + ox, key);
}

/* ---- a song ---- */

/* Name, artist and time from y; x: beside a small cover. */
static void words(const dk_t *k, int x, int y, int right) {
    const music_status_t *ms = media_session_status();
    const char *who = ms->artist[0] ? ms->artist : "Unknown artist";
    char t[16], s[260];
    int px = ui_px(22), big = 50, cy = y + 77;
    const char *title = ms->title[0] ? ms->title : "Untitled";
    while (big > 30 && font_measure(k->f, title, big, FONT_SEMIBOLD) > right - x) --big;
    font_draw_ellipsis(k->f, k->r, title, x, kb_ty(y + 22, big), right - x, big, FONT_SEMIBOLD, k->th->text);
    md_pos(ms->pos_sec, t, sizeof(t));
    int w = font_measure(k->f, t, px, FONT_MONO);
    font_draw(k->f, k->r, t, right - w, kb_ty(cy, px), px, FONT_MONO, k->th->muted);
    if (ms->playing) snprintf(s, sizeof(s), "%s", who); else snprintf(s, sizeof(s), "%s \xC2\xB7 %.200s", md_state(1), who);
    font_draw_ellipsis(k->f, k->r, s, x, kb_ty(cy, px), right - w - 24 - x, px, FONT_MEDIUM, k->th->muted);
}

static void music(app_ctx_t *ctx, SDL_Renderer *r, int show) {
    dk_t k = md_kit(ctx, r);
    const music_status_t *ms = media_session_status();
    media_display_mode_t dm = media_display_mode_get();
    int style = (int)media_viz_style_get(), viz = dm == DISP_VIZ || dm == DISP_ART_VIZ;
    double part = ms->dur_sec > 0 ? (double)ms->pos_sec / ms->dur_sec : 0;
    draw_rect(r, 0, 0, SCREEN_W, SCREEN_H, k.th->bg);
    if (dm == DISP_VIZ) media_viz_render(r, 0, 0, SCREEN_W, SCREEN_H, style, ms->playing, k.th);
    else {
        int x = 62;
        if (dm == DISP_ART_VIZ) {
            media_viz_render(r, 0, 0, SCREEN_W, 560, style, ms->playing, k.th);
            md_cover(&k, -1, (SDL_Rect){52, 574, 120, 120}, DK_PIC_R, k.th->bg);
            x = 192;
        } else if (dm == DISP_ART) md_cover(&k, -1, (SDL_Rect){262, 32, 500, 500}, 24, k.th->bg);
        else {   /* only the time, as large as it fits */
            char t[16];
            float p = 30;
            md_pos(ms->pos_sec, t, sizeof(t));
            while (p > 12 && dots_text_w(t, p) > 900) p -= 1;
            dots_text(r, t, SCREEN_W / 2, 332 - (int)(4.5f * p), p, k.th->text, DOTS_CENTER);
        }
        words(&k, x, 576, 964);
        if (!show) dk_track(&k, 52, 728, 57, 1, 16.2f, part, !viz);   /* one orange thing on a page: the picture has it */
    }
    if (!show) return;
    if (dm == DISP_VIZ) {
        dk_tile(&k, (SDL_Rect){16, 556, 992, 140});
        words(&k, 46, 584, 978);
    }
    char h[200];
    hint_t u = {ctx};
    memset(h, 0, sizeof(h));   /* compared as bytes */
    snprintf(h, sizeof(h), "[A] %s  [L1] Previous  [R1] Next  [Up] %s  [Y] Options  [B] Back  [X] Exit", ms->playing ? "Pause" : "Play", media_viz_style_name((media_viz_style_t)style));
    md_baked(&k, MD_HUD_HINT, (SDL_Rect){0, FOOT, SCREEN_W, SCREEN_H - FOOT}, 0, h, sizeof(h), hints, &u);
}

/* ---- a film ---- */

typedef struct { char title[256], state[16]; } name_t;

static void film_name(const dk_t *k, int ox, int oy, const void *key, void *u) {
    const name_t *s = key;
    int px = 38, w = 940 - dots_text_w(s->state, 3.6f) - 30;
    (void)u;
    draw_rrect(k->r, 16 + ox, 14 + oy, 992, 78, 22, k->th->surface);
    while (px > 24 && font_measure(k->f, s->title, px, FONT_SEMIBOLD) > w) --px;
    font_draw_ellipsis(k->f, k->r, s->title, 46 + ox, kb_ty(53 + oy, px), w, px, FONT_SEMIBOLD, k->th->text);
    dots_text(k->r, s->state, 978 + ox, 37 + oy, 3.6f, k->th->text, DOTS_RIGHT);
}

static void film_time(const dk_t *k, int ox, int oy, const void *key, void *u) {
    (void)u;
    md_time(k, (SDL_Rect){16 + ox, 582 + oy, 992, 112}, key, 4.4f, 10.0f, 3, k->th->surface);
}

static void film(app_ctx_t *ctx, SDL_Renderer *r, int show) {
    dk_t k = md_kit(ctx, r);
    if (video_player_active()) video_player_render(r, 0, 0, SCREEN_W, SCREEN_H);   /* covers the screen */
    else {
        draw_rect(r, 0, 0, SCREEN_W, SCREEN_H, (SDL_Color){0, 0, 0, 255});
        dots_pic(r, "tv", SCREEN_W / 2, 330, 9, (SDL_Color){0x8A, 0x86, 0x7B, 255}, DOTS_CENTER);
    }
    if (!show) return;
    name_t n;
    pad_t p, t;
    char h[200], fit[32];
    media_deck_item_t it[4];
    hint_t u = {ctx};
    memset(&n, 0, sizeof(n)); memset(&p, 0, sizeof(p)); memset(&t, 0, sizeof(t)); memset(h, 0, sizeof(h));   /* compared as bytes */
    const char *title = media_video_title(-1);
    snprintf(n.title, sizeof(n.title), "%s", title && title[0] ? title : "Video");
    snprintf(n.state, sizeof(n.state), "%s", md_state(0));
    md_baked(&k, MD_HUD_TITLE, (SDL_Rect){16, 14, 992, 78}, 1, &n, sizeof(n), film_name, NULL);
    media_pad_fill(&p, 0, 0, 1, "Hide");
    memcpy(t.pos, p.pos, sizeof(t.pos)); memcpy(t.dur, p.dur, sizeof(t.dur)); t.frac = p.frac;
    md_baked(&k, MD_HUD_TIME, (SDL_Rect){16, 582, 992, 112}, 1, &t, sizeof(t), film_time, NULL);
    media_deck_items(0, it);
    kb_sentence(fit, sizeof(fit), it[3].value);
    snprintf(h, sizeof(h), "[A] %s  [</>] 10 s  [L2/R2] 60 s  [F1] %s  [F2] %s  [B] Hide  [X] Exit", media_prefs_get()->video_playing ? "Pause" : "Play", it[2].value, fit);
    md_baked(&k, MD_HUD_HINT, (SDL_Rect){0, FOOT, SCREEN_W, SCREEN_H - FOOT}, 0, h, sizeof(h), hints, &u);
}

void md_hud_render(app_ctx_t *ctx, SDL_Renderer *r, int is_music, int show) {
    if (is_music) music(ctx, r, show); else film(ctx, r, show);
}
