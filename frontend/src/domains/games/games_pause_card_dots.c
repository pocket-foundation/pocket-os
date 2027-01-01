/* SPDX-License-Identifier: AGPL-3.0-only */
/* The music in the menu of a running game, new look: what plays, and the buttons that run it as tiles. The presses go
 * to media_card_action() (domains/media/media_session.h) as in the older look. */
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_pause_priv.h"
#include "domains/media/media_session.h"
#include "core/kb.h"
#include "core/ui.h"

#include <stdio.h>

#define X0 454
#define Y0 448
#define W0 564

static int loaded(void) {   /* a video behind a game counts as nothing */
    const char *t = media_session_now_title();
    if ((!media_session_connected() && !media_session_video_active()) || !t || !t[0]) return 0;
    return media_session_cur_video() ? !media_session_held() : media_session_has_track();
}

/* A tile with a sign over its button and word. */
static void key(const dk_t *k, SDL_Rect q, const char *id, const char *pic, const char *label, int on, int dead) {
    int px = ui_px(18) < 21 ? ui_px(18) : 21, ch = ui_m()->keycap_h, cw = kb_keychip(NULL, k->f, k->th, 0, 0, id);
    int tw = font_measure(k->f, label, px, FONT_SEMIBOLD), room = q.w - 16 - cw - 7, cy = q.y + q.h - 28;
    if (tw > room) tw = room;
    int x = q.x + (q.w - cw - 7 - tw) / 2;
    SDL_Color c = dead ? k->th->muted : k->th->text;
    draw_rrect(k->r, q.x, q.y, q.w, q.h, DK_R, on ? DOTS_ON : k->th->surface);
    dots_pic(k->r, pic, q.x + q.w / 2, q.y + 40, 3.6f, c, DOTS_CENTER);
    kb_keychip(k->r, k->f, k->th, x, cy - ch / 2, id);
    font_draw_ellipsis(k->f, k->r, label, x + cw + 7, kb_ty(cy, px), tw + 1, px, FONT_SEMIBOLD, c);
}

static void line(const dk_t *k, int x, int cy, int w, const char *id, const char *label) {
    int px = ui_px(18) < 20 ? ui_px(18) : 20, ch = ui_m()->keycap_h, cw = kb_keychip(k->r, k->f, k->th, x, cy - ch / 2, id);
    font_draw_ellipsis(k->f, k->r, label, x + cw + 7, kb_ty(cy, px), w - cw - 7, px, FONT_SEMIBOLD, k->th->text);
}

void gp_dots_card(app_ctx_t *ctx, SDL_Renderer *r, int list_open) {
    dk_t k = gd_kit(ctx, r);
    const theme_t *th = k.th;
    int has = loaded(), up = media_session_connected(), tp = ui_px(24), sp = ui_px(19), y = Y0 + 128;
    draw_rect(r, X0 - 6, Y0 - 6, SCREEN_W - X0 + 6, DK_BOT - Y0 + 6, th->bg);
    dk_tile(&k, (SDL_Rect){X0, Y0, W0, 116});
    if (!has) {
        font_draw(k.f, r, up ? "Nothing is playing" : "Music isn't available", X0 + 24, kb_ty(Y0 + 58, tp), tp, FONT_SEMIBOLD, th->muted);
        dots_pic(r, "note", X0 + W0 - 24, Y0 + 58, 4.4f, th->track, DOTS_RIGHT);
        if (up && !list_open) dk_key(&k, (SDL_Rect){X0, y, W0, 116}, "X", "Pick music", 0);
        return;
    }
    const music_status_t *s = media_session_status();
    int video = media_session_cur_video(), plays = media_session_now_playing(), away = media_remote_on();
    char sub[200], vol[16];
    snprintf(sub, sizeof(sub), "%s", video ? "Video" : s->artist[0] ? s->artist : "Unknown artist");
    if (away && !video) media_remote_words(sub, sizeof(sub));
    SDL_Rect art = {X0 + 12, Y0 + 12, 92, 92};
    SDL_Texture *t = video ? NULL : media_art_now(r, MEDIA_ART_MID);
    if (t) gd_fill(&k, t, NULL, art, 12, th->surface);
    else {
        draw_rrect(r, art.x, art.y, art.w, art.h, 12, th->surface_2);
        dots_pic(r, video ? "tv" : "note", art.x + 46, art.y + 46, 4, th->muted, DOTS_CENTER);
    }
    font_draw_ellipsis(k.f, r, media_session_now_title(), X0 + 122, kb_ty(Y0 + 34, tp), W0 - 142, tp, FONT_SEMIBOLD, th->text);
    font_draw_ellipsis(k.f, r, sub, X0 + 122, kb_ty(Y0 + 64, sp), W0 - 200, sp, FONT_MEDIUM, th->muted);
    if (!video && s->dur_sec > 0) {
        int p = s->pos_sec < 0 ? 0 : s->pos_sec > s->dur_sec ? s->dur_sec : s->pos_sec;
        dots_field(r, X0 + 120, Y0 + 84, 28, 1, (int)((long long)p * 28 / s->dur_sec), 12.4f, 0.78f, th->text, th->track);
    }
    if (plays) dots_pic(r, "bars", X0 + W0 - 20, Y0 + 74, 5, DOTS_LIVE, DOTS_RIGHT);
    const media_player_prefs_t *pp = media_prefs_get();
    int last = pp->repeat == REPEAT_OFF && !pp->shuffle && !s->queue && s->index + 1 >= s->count;
    key(&k, (SDL_Rect){X0, y, 128, 116}, "L1", "prev", "Back", 0, 0);
    key(&k, (SDL_Rect){X0 + 140, y, 128, 116}, "X", plays ? "pause" : "play", plays ? "Pause" : "Play", plays, 0);
    key(&k, (SDL_Rect){X0 + 280, y, 128, 116}, "R1", "next", "Next", 0, last);
    dk_tile(&k, (SDL_Rect){X0 + 420, y, W0 - 420, 116});
    int v = away ? s->out_vol : media_mixer_get()->music_vol, bx = X0 + 432, bw = W0 - 444, vp = 18, ch = ui_m()->keycap_h;
    snprintf(vol, sizeof(vol), "%d", v < 0 ? 0 : v > 100 ? 100 : v);
    if (!video) {
        kb_keychip(r, k.f, th, bx, y + 34 - ch / 2, "L2");
        kb_keychip(r, k.f, th, bx + bw - kb_keychip(NULL, k.f, th, 0, 0, "R2"), y + 34 - ch / 2, "R2");
        gd_center(&k, vol, bx + bw / 2, y + 34, bw, vp, FONT_MONO, th->text);
    }
    line(&k, bx, y + 82, bw, away ? "R3" : "Y", away ? "Play here" : list_open ? "Close" : "Music");
}
