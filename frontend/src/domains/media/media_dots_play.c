/* SPDX-License-Identifier: AGPL-3.0-only */
/* Both players in the new Console UI: a song with its name as large as it fits and its cover, a film with its picture and
 * what is set, and the page when nothing plays. The time and the keys under them are media_dots_keys.c. */
#include "domains/media/media_dots.h"
#include "domains/media/video_player.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

int md_title_fit(const dk_t *k, const char *s, int x, int y, int w, int h, int big, SDL_Color c) {
    int px = big, n = 1, lh = 0;
    for (;; px -= 2) {
        int wide = 0;
        lh = px * 116 / 100;
        n = kb_wrap(NULL, k->f, s, 0, 0, w, px, lh, 9, FONT_SEMIBOLD, c);
        for (const char *q = s; *q && !wide;) {
            char word[96];
            size_t len = strcspn(q, " ");
            snprintf(word, sizeof(word), "%.*s", (int)len, q);
            wide = font_measure(k->f, word, px, FONT_SEMIBOLD) > w;
            for (q += len; *q == ' ';) ++q;
        }
        if ((n * lh <= h && !wide) || px <= 24) break;
    }
    int most = h / lh > 0 ? h / lh : 1;
    return kb_wrap(k->r, k->f, s, x, y, w, px, lh, n < most ? n : most, FONT_SEMIBOLD, c) * lh;
}

/* ---- a song ---- */

typedef struct { char state[16], right[96], title[256], artist[160], album[160]; } song_t;

static void song_top(const dk_t *k, int ox, int oy, const void *key, void *u) {
    const song_t *s = key;
    int px = ui_px(20), x = 34 + ox;
    (void)u;
    dk_tile(k, (SDL_Rect){6 + ox, 6 + oy, 692, 308});
    dots_pic(k->r, "bars", 30 + ox, 52 + oy, 3.0f, k->th->text, DOTS_LEFT);
    dots_text(k->r, s->state, 74 + ox, 30 + oy, 3.6f, k->th->text, DOTS_LEFT);
    int room = 678 - 74 - dots_text_w(s->state, 3.6f) - 30, w = font_measure(k->f, s->right, px, FONT_MEDIUM);
    if (w > room) w = room;
    font_draw_ellipsis(k->f, k->r, s->right, 678 + ox - w, kb_ty(46 + oy, px), w + 1, px, FONT_MEDIUM, k->th->muted);
    md_title_fit(k, s->title, x, 88 + oy, 640, 174, 84, k->th->text);
    int ap = ui_px(23), bp = ui_px(20), aw = font_measure(k->f, s->artist, ap, FONT_SEMIBOLD);
    if (aw > 640) aw = 640;
    font_draw_ellipsis(k->f, k->r, s->artist, x, kb_ty(286 + oy, ap), aw + 1, ap, FONT_SEMIBOLD, k->th->text);
    if (s->album[0] && aw < 540) font_draw_ellipsis(k->f, k->r, s->album, x + aw + 18, kb_ty(287 + oy, bp), 640 - aw - 18, bp, FONT_MEDIUM, k->th->muted);
}

void md_now_render(app_ctx_t *ctx, SDL_Renderer *r, const char *back) {
    dk_t k = md_kit(ctx, r);
    const music_status_t *ms = media_session_status();
    int cnt = 0;
    const music_track_t *tr = media_session_queue(&cnt);
    int total = ms->count > 0 ? ms->count : cnt > 0 ? cnt : 1;
    song_t s;
    memset(&s, 0, sizeof(s));
    snprintf(s.state, sizeof(s.state), "%s", md_state(1));
    if (media_remote_on()) media_remote_words(s.right, sizeof(s.right));   /* a browser plays: always said */
    else snprintf(s.right, sizeof(s.right), "%d of %d", ms->index + 1, total);
    snprintf(s.title, sizeof(s.title), "%s", ms->title[0] ? ms->title : "Untitled");
    snprintf(s.artist, sizeof(s.artist), "%s", ms->artist[0] ? ms->artist : "Unknown artist");
    if (ms->index >= 0 && ms->index < cnt) snprintf(s.album, sizeof(s.album), "%s", tr[ms->index].album);
    md_baked(&k, MD_TOP, (SDL_Rect){0, 0, 704, 320}, 0, &s, sizeof(s), song_top, NULL);
    const SDL_Rect pic = {710, 6, 308, 308};
    md_cover(&k, -1, pic, DK_R, k.th->bg);
    if (!ms->playing) md_dim(&k, pic);
    md_keys(ctx, &k, 1, 0, back, (SDL_Rect){6, 326, 1012, 116});
}

/* ---- a film ---- */

typedef struct { char state[16], title[256], val[4][64]; int start; } film_t;

static void film_side(const dk_t *k, int ox, int oy, const void *key, void *u) {
    static const char *const NAME[4] = {"Video", "Subtitles", "Speed", "Aspect"};
    const film_t *s = key;
    int step = ui_px(33) > 36 ? 36 : ui_px(33), y = 378 - 12 - 4 * step + step / 2;
    (void)u;
    dk_tile(k, (SDL_Rect){678 + ox, 6 + oy, 340, 372});
    dots_text(k->r, s->state, 698 + ox, 24 + oy, 3.6f, k->th->text, DOTS_LEFT);
    md_title_fit(k, s->title, 700 + ox, 76 + oy, 300, y - step / 2 - 84, 42, k->th->text);
    for (int i = 0; i < 4; ++i) dk_fact(k, 700 + ox, y + i * step + oy, 298, NAME[i], s->val[i]);
}

void md_vctl_render(app_ctx_t *ctx, SDL_Renderer *r, const char *back) {
    dk_t k = md_kit(ctx, r);
    const SDL_Rect pic = {6, 6, 660, 372};
    int stopped = media_video_stopped(), nq = media_vq_count(), start = media_video_start_at();
    const char *title = media_video_title(-1);
    media_deck_item_t it[4];
    film_t s;
    memset(&s, 0, sizeof(s));
    media_deck_items(0, it);
    snprintf(s.state, sizeof(s.state), "%s", md_state(0));
    snprintf(s.title, sizeof(s.title), "%s", title && title[0] ? title : "Video");
    if (nq > 1) snprintf(s.val[0], sizeof(s.val[0]), "%d of %d", media_vq_index() + 1, nq); else snprintf(s.val[0], sizeof(s.val[0]), "Single video");
    snprintf(s.val[1], sizeof(s.val[1]), "%s", it[0].value);
    snprintf(s.val[2], sizeof(s.val[2]), "%s", it[2].value);
    snprintf(s.val[3], sizeof(s.val[3]), "%s", it[3].value);
    if (video_player_active()) {
        draw_rect(r, pic.x, pic.y, pic.w, pic.h, (SDL_Color){0, 0, 0, 255});
        video_player_render(r, pic.x, pic.y, pic.w, pic.h);
        if (!stopped && !media_prefs_get()->video_playing) md_dim(&k, pic);
        dots_round(r, pic, DK_R, k.th->bg);
    } else {
        draw_rrect(r, pic.x, pic.y, pic.w, pic.h, DK_R, k.th->surface);
        if (stopped) {
            char t[64], c[16];
            media_fmt_short(start, c, sizeof(c));
            snprintf(t, sizeof(t), start > 0 ? "Goes on at %s" : "Starts from the beginning", c);
            dots_text(r, "Stopped", pic.x + pic.w / 2, 158, 5, k.th->text, DOTS_CENTER);
            font_draw_center(k.f, r, t, pic.x + pic.w / 2, kb_ty(236, ui_px(22)), ui_px(22), FONT_MEDIUM, k.th->muted);
        } else dots_pic(r, "tv", pic.x + pic.w / 2, pic.y + pic.h / 2, 8, k.th->muted, DOTS_CENTER);
    }
    md_baked(&k, MD_TOP, (SDL_Rect){672, 0, 352, 384}, 0, &s, sizeof(s), film_side, NULL);
    md_keys(ctx, &k, 0, 0, back, (SDL_Rect){6, 390, 1012, 52});
}

/* ---- nothing plays ---- */

void md_idle_render(app_ctx_t *ctx, SDL_Renderer *r, int is_music, int down, const char *back) {
    dk_t k = md_kit(ctx, r);
    if (down) {
        dk_empty(&k, (SDL_Rect){6, 6, 1012, 692}, "music", "Music isn't running", "Your songs are still on the card. Restart the handheld to start the music service again.");
        return;
    }
    dk_empty(&k, (SDL_Rect){6, 6, 1012, 436}, is_music ? "music" : "video", "Nothing is playing",
             ui_ab(is_music ? "Press A and choose a song. It plays on while you do something else." : "Press A and choose something to watch."));
    md_keys(ctx, &k, is_music, 1, back, (SDL_Rect){0, 0, 0, 0});
}

const char *md_player_hint(const char *back, int idle, int stop, int away) {
    static char h[160];
    (void)idle;
    snprintf(h, sizeof(h), "[B] %s%s%s  [MENU] Control Center  [HOME] Recents", back, stop || away ? "  [R3] " : "", away ? "Play Here" : stop ? "Stop" : "");
    return h;
}
