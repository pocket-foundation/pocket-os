/* SPDX-License-Identifier: AGPL-3.0-only */
/* Up Next (docs/ux/01-media-apps.md §2.4.2): the list that plays. Music: A
 * jumps to a song, Y picks it up (Up/Down carry it, A puts it down, B puts it
 * back), X takes it out of the queue (never out of a playlist or off the
 * card). Above the rows (Up from the first row, Left / Right between them):
 * "clear" (after a confirmation, only the playing item stays) and "save as
 * playlist" (names a new playlist on the keyboard). Lists clamp at both ends.
 * A library video: A jumps, B
 * closes. A video of a mixed queue (Files folder, playlist) shows the same
 * daemon queue as music, songs and videos together (§4). */
#include "domains/media/media_ui.h"
#include "domains/media/media_dots.h"
#include "core/sprite.h"
#include "domains/media/media_pl.h"
#include "domains/media/media_session.h"
#include "domains/media/media_session_priv.h"
#include "core/ui.h"
#include "core/kb_form.h"

#include <stdio.h>
#include <string.h>

typedef struct { int is_music, cur; const music_track_t *tracks; } queue_ctx_t;
static int g_first = -1;   /* first visible row (edge scrolling); -1 = centre the current item on open */

/* Row -> queue index while a song is carried (the same rotation as playlists). */
static int q_src(int row) {
    int f = g_mui.queue_from, a = g_mui.queue_sel;
    if (!g_mui.queue_move || f == a) return row;
    if (row == a) return f;
    if (f < a && row >= f && row < a) return row + 1;
    if (a < f && row > a && row <= f) return row - 1;
    return row;
}

/* The daemon's queue: music, or a video that is one of its items. */
static int dq(int is_music) { return is_music || media_video_queued(); }

void media_queue_open(int is_music) {
    is_music = dq(is_music);
    int cnt = 0;
    if (is_music) media_session_queue(&cnt); else cnt = media_vq_count();
    int sel = is_music ? media_session_status()->index : media_vq_index();
    if (sel >= cnt) sel = cnt - 1;
    if (sel < 0) sel = 0;
    g_mui.queue_open = 1;
    g_mui.queue_sel = sel;
    g_mui.queue_move = 0;
    g_first = -1;
}

static void carry(app_ctx_t *ctx, input_action_t act, int cnt) {
    int *s = &g_mui.queue_sel;
    if (act == ACT_UP && *s > 0) (*s)--;
    else if (act == ACT_DOWN && *s < cnt - 1) (*s)++;
    else if (act == ACT_CONFIRM || act == ACT_BACK) {
        int from = g_mui.queue_from;
        g_mui.queue_move = 0;
        if (act == ACT_BACK) *s = from;
        else if (*s != from) {
            if (media_queue_move(from, *s) == 0) shell_toast(ctx, "Moved", 0);
            else { shell_toast(ctx, "Couldn't move the song", 1); *s = from; }
        }
    }
}

void media_queue_on_action(app_ctx_t *ctx, input_action_t act, int is_music) {
    is_music = dq(is_music);
    int cnt = 0;
    if (is_music) media_session_queue(&cnt); else cnt = media_vq_count();
    int *s = &g_mui.queue_sel;
    if (g_mui.queue_move) { carry(ctx, act, cnt); return; }
    if (act == ACT_BACK || (act == ACT_SEC && !is_music)) { g_mui.queue_open = 0; return; }
    if (cnt <= 0) return;
    if (*s < 0) {   /* the header keys: -2 "clear", -1 "save as playlist" */
        if (act == ACT_LEFT || act == ACT_RIGHT) *s = act == ACT_LEFT ? -2 : -1;
        else if (act == ACT_DOWN) *s = 0;
        else if (act == ACT_CONFIRM && *s == -1) { g_mui.queue_open = 0; media_plui_name_new("q", "the queue"); }
        else if (act == ACT_CONFIRM && cnt < 2) shell_toast(ctx, "Only the playing song is in up next", 0);
        else if (act == ACT_CONFIRM) { g_mui.queue_open = 0; media_plui_confirm_clear(); }
        return;
    }
    if (act == ACT_UP)   *s = *s > 0 ? *s - 1 : is_music ? -1 : 0;
    if (act == ACT_DOWN && *s < cnt - 1) (*s)++;
    if (act == ACT_LEFT || act == ACT_L2)  { *s -= 5; if (*s < 0) *s = 0; }
    if (act == ACT_RIGHT || act == ACT_R2) { *s += 5; if (*s >= cnt) *s = cnt - 1; }
    if (act == ACT_CONFIRM) {
        if (is_music) { char cmd[32]; snprintf(cmd, sizeof(cmd), "SELECT %d", *s); media_session_cmd(cmd); }
        else media_vq_select(*s);
        g_mui.queue_open = 0;
    } else if (is_music && act == ACT_SEC && cnt > 1) {
        g_mui.queue_move = 1;
        g_mui.queue_from = *s;
    } else if (is_music && act == ACT_CTX) {
        if (cnt < 2) { shell_toast(ctx, "The last song stays in the queue", 1); return; }
        if (media_queue_remove(*s) != 0) { shell_toast(ctx, "Couldn't remove the song", 1); return; }
        shell_toast(ctx, "Removed from up next", 0);
        if (*s >= cnt - 1) *s = cnt - 2;
    }
}

const char *media_queue_hint(int is_music) {
    if (ui_dots()) return md_queue_hint(dq(is_music));
    if (!dq(is_music)) return "[Up/Down] Select  [A] Play  [B] Close";
    if (g_mui.queue_move) return "[Up/Down] Move  [A] Put Here  [B] Put Back";
    if (g_mui.queue_sel == -2) return "[A] Clear Up Next  [Left/Right] Choose  [Down] Songs  [B] Close";
    if (g_mui.queue_sel < 0) return "[A] Save as Playlist  [Left/Right] Choose  [Down] Songs  [B] Close";
    return "[A] Play  [Y] Move  [X] Remove  [B] Close";
}

static void queue_row(app_ctx_t *ctx, SDL_Renderer *r, int i, int x, int y, int w, int h, int foc, void *u) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const queue_ctx_t *q = u;
    int k = q->is_music ? q_src(i) : i, moving = g_mui.queue_move && i == g_mui.queue_sel;
    const char *t = q->is_music ? q->tracks[k].title : media_vq_title(k);
    const char *s = !q->is_music ? media_vq_meta(k) : q->tracks[k].video ? "video"
                  : q->tracks[k].artist[0] ? q->tracks[k].artist : "Unknown artist";
    char n[12]; snprintf(n, sizeof(n), "%d", i + 1);
    theme_t on_plate = kb_row_theme(th, foc);
    if (!ui_console()) {   /* Keybed: number, title, artist columns */
        th = &on_plate;
        if (k == q->cur) kb_play_marker(r, th, x + 30, y + 18);
        else font_draw_tnum_right(f, r, n, x + 54, kb_ty(y + 30, 16), 16, FONT_MEDIUM, th->muted);
        font_draw_ellipsis(f, r, t, x + 76, kb_ty(y + 30, 21), 400, 21, FONT_SEMIBOLD, th->text);
        if (moving) font_draw_right(f, r, "Moving", x + w - 16, kb_ty(y + 30, 18), 18, FONT_SEMIBOLD, th->accent_ink);
        font_draw_ellipsis(f, r, s, x + 496, kb_ty(y + 30, 18), w - 512 - (moving ? 90 : 0), 18, FONT_REGULAR, th->muted);
        return;
    }
    const ui_metrics_t *m = ui_m();
    int cy = y + h / 2, tx = x + 78;
    SDL_Color fg = foc ? (SDL_Color){24, 26, 36, 255} : (SDL_Color){246, 246, 250, 255};
    SDL_Color mu = foc ? (SDL_Color){92, 98, 116, 255} : (SDL_Color){188, 194, 210, 230};
    if (k == q->cur) sprite_glyph(r, GLYPH_PLAY, 22, x + 42, cy, foc ? fg : (SDL_Color){246, 246, 250, 240});
    else font_draw_tnum_right(f, r, n, x + 56, kb_ty(cy, m->meta_px), m->meta_px, FONT_MEDIUM, mu);
    int nw = 0;
    if (moving || k == q->cur) {
        const char *tag = moving ? "Moving" : "Playing";
        int pw = font_measure(f, tag, m->meta_px, FONT_BOLD) + 22;
        SDL_Color pbg = moving ? th->accent : (foc ? (SDL_Color){24, 26, 36, 220} : (SDL_Color){255, 255, 255, 34});
        SDL_Color pfg = (SDL_Color){248, 248, 252, 255};
        draw_rrect(r, x + w - 18 - pw, cy - 16, pw, 32, 16, pbg);
        font_draw_center(f, r, tag, x + w - 18 - pw / 2, kb_ty(cy, m->meta_px), m->meta_px, FONT_BOLD, pfg);
        nw = pw + 24;
    }
    font_draw_ellipsis(f, r, t, tx, kb_ty(cy - 13, m->secondary_px), w - (tx - x) - 24 - nw, m->secondary_px, FONT_BOLD, fg);
    font_draw_ellipsis(f, r, s, tx, kb_ty(cy + 15, m->meta_px), w - (tx - x) - 24 - nw, m->meta_px, FONT_MEDIUM, mu);
}

/* Header keys ("clear", "save as playlist"), focused when the cursor is on them. */
static int head_key(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const char *lbl, int rx, int cy, int px, int foc) {
    int kh = ui_console() ? 44 : 44, kw = font_measure(f, lbl, px, FONT_SEMIBOLD) + 34, kx = rx - kw;
    if (ui_console()) {
        SDL_Color bg = foc ? (SDL_Color){246, 246, 250, 248} : (SDL_Color){255, 255, 255, 30};
        SDL_Color fg = foc ? (SDL_Color){24, 26, 36, 255} : (SDL_Color){236, 240, 248, 240};
        if (foc) draw_rrect(r, kx - 3, cy - kh / 2 - 3, kw + 6, kh + 6, 17, (SDL_Color){255, 255, 255, 64});
        draw_rrect(r, kx, cy - kh / 2, kw, kh, 14, bg);
        font_draw_center(f, r, lbl, kx + kw / 2, kb_ty(cy, px), px, FONT_SEMIBOLD, fg);
        return kw;
    }
    SDL_Color fg = kb_key(r, th, kx, cy - kh / 2, kw, kh, KEY_MOD, foc);
    font_draw_center(f, r, lbl, kx + kw / 2, kb_ty(cy, px), px, FONT_SEMIBOLD, fg);
    return kw;
}

/* The new Console UI's page: the same checks as below, then its own drawing. */
static void dots_page(app_ctx_t *ctx, SDL_Renderer *r, int is_music, int total, int cur) {
    if (g_mui.queue_sel >= total) g_mui.queue_sel = total - 1;
    if (g_mui.queue_sel < 0 && total <= 0) g_mui.queue_sel = 0;
    if (g_mui.queue_move && (g_mui.queue_from >= total || g_mui.queue_sel < 0)) g_mui.queue_move = 0;
    md_queue_render(ctx, r, is_music, is_music ? q_src : NULL, total, cur);
}

void media_queue_render(app_ctx_t *ctx, SDL_Renderer *r, int is_music) {
    is_music = dq(is_music);
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int count = 0, cur = is_music ? media_session_status()->index : media_vq_index(), con = m->console;
    const music_track_t *tracks = media_session_queue(&count);
    int total = is_music ? count : media_vq_count();
    const int rh = con ? 82 : 60, gap = con ? 10 : 0, head = con ? 84 : 76;
    const int top = con ? ui_content_top() : 0;   /* console: the sheet stays under the top bar's title and clock */
    int rows = con ? ui_rows_fit(KB_CONTENT_H - top - 16 - head - 24, rh, gap) : 7;
    int shown = total < 1 ? 3 : (total < rows ? total : rows);   /* console: the panel hugs its rows */
    const int x = con ? 62 : 132, w = con ? 900 : 760;
    const int h = con ? head + shown * (rh + gap) - gap + 24 : 520, y = con ? top + (KB_CONTENT_H - top - h) / 2 : 96;
    const int tpx = ui_title_px(), mpx = ui_meta_px(), hy = y + (con ? 44 : 40);
    if (ui_dots()) { dots_page(ctx, r, is_music, total, cur); return; }
    if (con) kb_panel_box(r, th, x, y, w, h);
    else kb_panel(r, th, x, y, w, h);
    font_draw(f, r, "Up next", x + 28, kb_ty(hy, tpx), tpx, FONT_BOLD, th->text);
    char cnt[32]; snprintf(cnt, sizeof(cnt), "%d / %d", total > 0 ? cur + 1 : 0, total);
    int rx = x + w - 28;
    if (is_music && total > 0) {
        rx -= head_key(r, f, th, "Save as playlist", rx, hy, ui_meta_px(), g_mui.queue_sel == -1) + 12;
        rx -= head_key(r, f, th, "Clear", rx, hy, ui_meta_px(), g_mui.queue_sel == -2) + 24;
    }
    font_draw_tnum_right(f, r, cnt, rx, kb_ty(hy, mpx), mpx, FONT_MEDIUM, th->muted);
    if (total <= 0) {
        int bpx = con ? m->primary_px : 24, spx = con ? m->meta_px : 18;
        font_draw_center(f, r, "The queue is empty", x + w / 2, kb_ty(con ? y + h / 2 + 10 : y + 230, bpx), bpx, FONT_SEMIBOLD, th->text);
        font_draw_center(f, r, "Pick a track or video and it will queue up here.", x + w / 2,
                         kb_ty(con ? y + h / 2 + 54 : y + 270, spx), spx, FONT_REGULAR, th->muted);
        return;
    }
    if (g_mui.queue_sel >= total) g_mui.queue_sel = total - 1;   /* the queue shrank meanwhile (web companion) */
    if (g_mui.queue_move && (g_mui.queue_from >= total || g_mui.queue_sel < 0)) g_mui.queue_move = 0;
    const int ry0 = y + head;
    int sel = g_mui.queue_sel < 0 ? 0 : g_mui.queue_sel;
    if (g_first < 0) g_first = sel - rows / 2;   /* opens with the current item in the middle */
    ui_scroll_follow(&g_first, sel, rows, total);
    int start = g_first;
    static media_list_mo_t mo;
    queue_ctx_t q = {is_music, cur, tracks};
    media_list_t l = {x + 16, ry0, w - 32, rows * (rh + gap) - gap, rh, gap, total, g_mui.queue_sel < 0 ? -1 : sel,
                      start, con, (unsigned)is_music};
    media_list_draw(ctx, r, &mo, &l, queue_row, &q);
}
