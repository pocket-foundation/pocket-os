/* SPDX-License-Identifier: AGPL-3.0-only */
/* The key deck under the player's stage: one set of slots for a song and a
 * video (docs/ux/01-media-apps.md §2.2.1, §3.2.2). Row 1 is the transport in
 * the order time runs: L2, Left, L1, A, R1, Right, R2. Row 2 is the four
 * switches of this item with their value: Up, Down, F1, F2. Nothing takes
 * focus: every key shows the button that does it (kb_keychip_on) and is a
 * legend, not a target. X, Y, R3 and B are in the hint bar. Modern ui: Keybed
 * keys. Console ui: one glass dock with two lines of key chips. */
#include "domains/media/media_ui.h"
#include "domains/media/media_session.h"
#include "core/sprite.h"
#include "core/ui.h"

#include <stdio.h>

void media_deck_items(int is_music, media_deck_item_t it[4]) {
    static char v[4][48];
    const media_player_prefs_t *pr = media_prefs_get();
    int stopped = !is_music && media_video_stopped();
    int n = 0, idx;
    if (is_music) {
        const music_status_t *ms = media_session_status();
        media_session_queue(&n);
        if (ms->count > 0) n = ms->count;
        idx = ms->index;
        int liked = media_liked_current();
        it[0] = (media_deck_item_t){"Up", "Favourite", liked ? "On" : "Off", liked, 0};
        kb_sentence(v[3], sizeof(v[3]), media_repeat_label(pr->repeat));
        it[2] = (media_deck_item_t){"F1", "Shuffle", pr->shuffle ? "On" : "Off", pr->shuffle, 0};
        it[3] = (media_deck_item_t){"F2", "Repeat", v[3], pr->repeat != REPEAT_OFF, 0};
    } else {
        static const double rates[5] = {0.5, 1.0, 1.5, 2.0, 2.5};
        n = media_vq_count();
        idx = media_vq_index();
        kb_sentence(v[0], sizeof(v[0]), stopped ? "Not loaded" : media_sub_label());
        snprintf(v[2], sizeof(v[2]), "%.2f\xC3\x97", rates[media_speed_cur()]);
        kb_sentence(v[3], sizeof(v[3]), media_pic_label());
        it[0] = (media_deck_item_t){"Up", "Subtitles", v[0], 0, stopped};
        it[2] = (media_deck_item_t){"F1", "Speed", v[2], media_speed_cur() != 1, 0};
        it[3] = (media_deck_item_t){"F2", "Aspect", v[3], 0, 0};
    }
    if (n < 1) n = 1;
    if (idx < 0 || idx >= n) idx = 0;
    snprintf(v[1], sizeof(v[1]), "%02d / %02d", idx + 1, n);
    it[1] = (media_deck_item_t){"Down", "Up next", v[1], 0, 0};
}

int media_legend(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int cy, int maxw,
                 const char *k1, const char *k2, const char *label, const char *val, int on) {
    const ui_metrics_t *m = ui_m();
    int px = m->meta_px, kh = m->keycap_h, x0 = x;
    SDL_Color lc = on ? (SDL_Color){206, 210, 222, 235} : (SDL_Color){150, 154, 170, 200};
    SDL_Color vc = on ? (SDL_Color){248, 248, 252, 255} : lc;
    x += kb_keychip_on(r, f, th, x, cy - kh / 2, k1, KEY_ALPHA) + (k2 ? 6 : 10);
    if (k2) x += kb_keychip_on(r, f, th, x, cy - kh / 2, k2, KEY_ALPHA) + 10;
    x += font_draw(f, r, label, x, kb_ty(cy, px), px, FONT_MEDIUM, val ? lc : vc);
    if (!val) return x - x0;
    x += 8;
    int room = maxw > 0 ? x0 + maxw - x : 400;
    if (font_measure(f, val, px, FONT_SEMIBOLD) <= room) x += font_draw(f, r, val, x, kb_ty(cy, px), px, FONT_SEMIBOLD, vc);   /* whole, or not at all */
    return x - x0;
}

/* What works now: a stopped video only plays (and steps with a queue). */
typedef struct { int is_music, playing, seek, step; char big[12]; } deck_st_t;

static deck_st_t state(int is_music) {
    deck_st_t s = {is_music, 0, 1, 1, ""};
    if (is_music) s.playing = media_session_status()->playing;
    else {
        int stopped = media_video_stopped();
        s.playing = !stopped && media_prefs_get()->video_playing;
        s.seek = !stopped;
        s.step = media_vq_count() > 1;
    }
    snprintf(s.big, sizeof(s.big), "%d s", is_music ? 30 : 60);
    return s;
}

#define DECK_X 32
#define DECK_W 960
#define M_ROW1_Y 550
#define M_ROW1_H 72
#define M_ROW2_Y 632
#define M_ROW2_H 60
#define C_DOCK_H 138

int media_deck_top(void) { return ui_console() ? ui_content_bot() - 10 - C_DOCK_H : M_ROW1_Y; }

static void modern(app_ctx_t *ctx, SDL_Renderer *r, const deck_st_t *s) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const int kh = ui_m()->keycap_h;
    static const char *const keys[7] = {"L2", "Left", "L1", "A", "R1", "Right", "R2"};
    char lab[7][16];
    snprintf(lab[0], 16, "\xE2\x88\x92%s", s->big); snprintf(lab[1], 16, "\xE2\x88\x92" "10 s"); snprintf(lab[2], 16, "Prev");
    snprintf(lab[3], 16, "%s", s->playing ? "Pause" : "Play");
    snprintf(lab[4], 16, "Next"); snprintf(lab[5], 16, "+10 s"); snprintf(lab[6], 16, "+%s", s->big);
    int x = DECK_X;
    for (int k = 0; k < 7; ++k) {
        int w = k == 3 ? 180 : 120, y = M_ROW1_Y, h = M_ROW1_H;
        int off = k == 3 ? 0 : (k == 2 || k == 4) ? !s->step : !s->seek;
        kb_key_style_t st = k == 3 ? KEY_PLAY : (k == 2 || k == 4) ? KEY_ALPHA : KEY_MOD;
        SDL_Color lc = kb_key(r, th, x, y, w, h, st, 0);
        if (off) lc = th->muted;
        int cw = kb_keychip(NULL, f, th, 0, 0, keys[k]);
        if (k == 3) {   /* play: chip, glyph and label in one line */
            int lw = font_measure(f, lab[k], 20, FONT_SEMIBOLD), gx = x + (w - cw - 10 - 30 - 8 - lw) / 2;
            kb_keychip_on(r, f, th, gx, y + (h - kh) / 2, keys[k], st);
            sprite_glyph(r, s->playing ? GLYPH_PAUSE : GLYPH_PLAY, 30, gx + cw + 10 + 15, y + h / 2, lc);
            font_draw(f, r, lab[k], gx + cw + 10 + 30 + 8, kb_ty(y + h / 2, 20), 20, FONT_SEMIBOLD, lc);
        } else {        /* chip and label side by side; a key that does nothing now hides its chip */
            int lw = font_measure_tnum(f, lab[k], 18, FONT_MEDIUM), tot = (off ? 0 : cw + 10) + lw, gx = x + (w - tot) / 2;
            if (!off) { kb_keychip_on(r, f, th, gx, y + (h - kh) / 2, keys[k], st); gx += cw + 10; }
            font_draw_tnum(f, r, lab[k], gx, kb_ty(y + h / 2, 18), 18, FONT_MEDIUM, lc);
        }
        x += w + 10;
    }
    media_deck_item_t it[4];
    media_deck_items(s->is_music, it);
    const int w = (DECK_W - 3 * 12) / 4;
    for (int k = 0; k < 4; ++k) {
        int kx = DECK_X + k * (w + 12), cy = M_ROW2_Y + M_ROW2_H / 2, tx = kx + 12;
        SDL_Color lc = kb_key(r, th, kx, M_ROW2_Y, w, M_ROW2_H, KEY_ALPHA, 0);
        if (it[k].dim) lc = th->muted;
        else tx += kb_keychip_on(r, f, th, tx, cy - kh / 2, it[k].chip, KEY_ALPHA) + 10;
        int lw = font_draw(f, r, it[k].label, tx, kb_ty(cy, 18), 18, FONT_MEDIUM, th->muted);
        int room = kx + w - 14 - (tx + lw + 10), vw = font_measure_tnum(f, it[k].value, 18, FONT_SEMIBOLD);
        if (room < 24) continue;
        if (vw > room) vw = room;
        font_draw_ellipsis(f, r, it[k].value, kx + w - 14 - vw, kb_ty(cy, 18), room, 18, FONT_SEMIBOLD,
                           it[k].on ? th->accent_ink : lc);
    }
}

static void console(app_ctx_t *ctx, SDL_Renderer *r, const deck_st_t *s) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const int kh = ui_m()->keycap_h, y = media_deck_top(), x0 = DECK_X + 26, w = DECK_W - 52;
    draw_rrect(r, DECK_X + 2, y + 8, DECK_W - 4, C_DOCK_H, 28, (SDL_Color){0, 0, 0, 56});
    draw_rrect(r, DECK_X, y, DECK_W, C_DOCK_H, 26, (SDL_Color){22, 24, 34, 192});
    draw_ring(r, DECK_X, y, DECK_W, C_DOCK_H, 26, 2, (SDL_Color){255, 255, 255, 34});
    int y1 = y + 18 + kh / 2, y2 = y1 + kh + 18, gap = 24, iw = (w - 3 * gap) / 4, x = x0;
    /* line 1: the transport, in the same four columns as line 2 */
    media_legend(r, f, th, x, y1, iw, "A", NULL, s->playing ? "Pause" : "Play", NULL, 1);
    media_legend(r, f, th, x + (iw + gap), y1, iw, "L1", "R1", "Skip", NULL, s->step);
    char big[20];
    snprintf(big, sizeof(big), "Seek %s", s->big);
    media_legend(r, f, th, x + 2 * (iw + gap), y1, iw, "</>", NULL, "Seek 10 s", NULL, s->seek);
    media_legend(r, f, th, x + 3 * (iw + gap), y1, iw, "L2", "R2", big, NULL, s->seek);
    media_deck_item_t it[4];
    media_deck_items(s->is_music, it);
    for (int k = 0; k < 4; ++k)
        media_legend(r, f, th, x + k * (iw + gap), y2, iw, it[k].chip, NULL, it[k].label, it[k].value, !it[k].dim);
}

void media_deck_render(app_ctx_t *ctx, SDL_Renderer *r, int is_music) {
    deck_st_t s = state(is_music);
    if (ui_console()) console(ctx, r, &s); else modern(ctx, r, &s);
}
