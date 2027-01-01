/* SPDX-License-Identifier: AGPL-3.0-only */
/* Up next and Options of both players in the new Console UI: whole pages with their name in dots, rows at the left and
 * a tile about what plays at the right. What a row does is in media_queue.c and media_sheets.c. */
#include "domains/media/media_dots.h"
#include "domains/media/media_library.h"
#include "domains/media/media_session_priv.h"
#include "domains/media/media_vsheet.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

void md_page(const dk_t *k, const char *name) {
    draw_rect(k->r, 0, 0, SCREEN_W, DK_BOT, k->th->bg);
    dk_head(k, name, NULL);
}

void md_list(const dk_t *k, SDL_Rect area, int row_h, int n, int sel, unsigned key, md_row_fn fn, void *u) {
    static md_scroll_t sc;
    int pitch = row_h + 3, sy = md_scroll(&sc, key, sel < 0 ? 0 : sel, n, pitch, area.h);
    SDL_Rect clip = {0, area.y, SCREEN_W, area.h};
    SDL_RenderSetClipRect(k->r, &clip);
    for (int i = sy / pitch; i < n && i * pitch - sy < area.h; ++i) {
        SDL_Rect q = {area.x, area.y + i * pitch - sy, area.w, row_h};
        if (sy % pitch == 0 && q.y + q.h > area.y + area.h) break;
        fn(k, i, q, i == sel, i == n - 1, u);
    }
    SDL_RenderSetClipRect(k->r, NULL);
}

void md_value(const dk_t *k, SDL_Rect q, const char *v, int foc, int arrows, int can_l, int can_r) {
    int px = ui_px(19), cy = q.y + q.h / 2, x = q.x + q.w - 18;
    SDL_Color on = kb_row_fg(k->th, foc), off = kb_row_muted(k->th, foc);
    float a = 7;
    if (arrows) {
        draw_tri(k->r, (float)x - a, (float)cy - a, (float)x - a, (float)cy + a, (float)x + 2, (float)cy, can_r ? on : off);
        x -= 24;
    }
    int style = v[0] >= 'A' && v[0] <= 'Z' ? FONT_MEDIUM : FONT_MONO, w = font_measure(k->f, v, px, style);
    font_draw(k->f, k->r, v, x - w, kb_ty(cy, px), px, style, arrows ? on : off);
    if (arrows) { float l = (float)(x - w - 15); draw_tri(k->r, l, (float)cy - a, l, (float)cy + a, l - 9, (float)cy, can_l ? on : off); }
}

/* ---- up next ---- */

int md_queue_lib(int k) {
    int n = 0, qn = 0, li;
    const music_track_t *t = media_session_tracks(&n), *q = media_session_queue(&qn);
    if (k == media_session_status()->index) return -1;
    li = media_session_status()->queue == 0 ? k : media_list_lib_index(k, qn);
    return k < qn && li >= 0 && li < n && strcmp(t[li].title, q[k].title) == 0 ? li : -2;
}

typedef struct { int (*src)(int row); const music_track_t *q; int music, cur, qn; } uq_t;

static void uq_row(const dk_t *k, int i, SDL_Rect q, int foc, int last, void *vu) {
    const uq_t *u = vu;
    int s = u->src ? u->src(i) : i, now = s == u->cur;
    char label[256], sub[280], val[24], no[12];
    dk_row_t w = {.label = label, .sub = sub, .art_w = 60, .live = now};
    SDL_Rect p = {q.x + 10, q.y + (q.h - 60) / 2, 60, 60};
    SDL_Color behind = kb_row_focused(foc) ? k->th->inv_fill : k->th->bg;
    snprintf(no, sizeof(no), "%d", i + 1);
    if (g_mui.queue_move && i == g_mui.queue_sel) snprintf(val, sizeof(val), "Moving");
    else snprintf(val, sizeof(val), "%s", no);
    if (u->music) {
        const music_track_t *t = &u->q[s];
        char len[16] = "";
        const char *who = t->video ? "Video" : t->artist[0] ? t->artist : "Unknown artist";
        snprintf(label, sizeof(label), "%s", t->title);
        if (now) snprintf(sub, sizeof(sub), "%s \xC2\xB7 %.180s", media_session_tab() == MEDIA_TAB_VIDEO ? md_state(0) : md_state(1), who);
        else snprintf(sub, sizeof(sub), "%.180s", who);
        if (t->dur_sec > 0) media_fmt_short(t->dur_sec, len, sizeof(len));
        if (len[0] && val[0] != 'M') {   /* time above, place below */
            int vp = ui_px(18), a = font_measure(k->f, len, vp, FONT_MONO), b = font_measure(k->f, no, vp, FONT_MONO), rx = q.x + q.w - 18, cy = q.y + q.h / 2;
            SDL_Color mu = kb_row_muted(k->th, foc);
            int room = (a > b ? a : b) + 14, x = q.x + 86, tx = rx - room, px = ui_px(22), sp = ui_px(18);
            dk_plate(k, q, x, foc, last);
            if (now) { dots_pic(k->r, "bars", tx, cy, 2.3f, DOTS_LIVE, DOTS_RIGHT); tx -= 40; }
            font_draw_ellipsis(k->f, k->r, label, x, kb_ty(cy - sp * 6 / 10 - 1, px), tx - x, px, FONT_SEMIBOLD, kb_row_fg(k->th, foc));
            font_draw_ellipsis(k->f, k->r, sub, x, kb_ty(cy + px * 6 / 10 + 1, sp), tx - x, sp, FONT_MEDIUM, mu);
            font_draw(k->f, k->r, len, rx - a, kb_ty(cy - 13, vp), vp, FONT_MONO, mu);
            font_draw(k->f, k->r, no, rx - b, kb_ty(cy + 14, vp), vp, FONT_MONO, mu);
        } else { w.value = val; dk_row(k, q, &w, foc, last); }
        if (t->video) md_plate(k, "tv", p, 8, behind); else md_cover(k, md_queue_lib(s), p, 8, behind);
        return;
    }
    int li = media_vq_lib(s);
    snprintf(label, sizeof(label), "%s", media_vq_title(s));
    snprintf(sub, sizeof(sub), "%s%s%.200s", now ? md_state(0) : "", now ? " \xC2\xB7 " : "", media_vq_meta(s));
    w.value = val;
    dk_row(k, q, &w, foc, last);
    if (now) md_video(k, media_video_cur_path(), p, 8, behind);
    else if (li >= 0) md_video(k, media_lib_video_path(li), p, 8, behind);
    else md_plate(k, "tv", p, 8, behind);
}

static void head_key(const dk_t *k, SDL_Rect q, const char *s, int foc) {
    int px = ui_px(20);
    while (px > 16 && font_measure(k->f, s, px, FONT_SEMIBOLD) > q.w - 24) --px;
    foc = kb_row_focused(foc);
    draw_rrect(k->r, q.x, q.y, q.w, q.h, 18, foc ? k->th->inv_fill : k->th->surface);
    font_draw_center(k->f, k->r, s, q.x + q.w / 2, kb_ty(q.y + q.h / 2, px), px, FONT_SEMIBOLD, foc ? k->th->inv_fg : k->th->text);
}

static void left_key(const dk_t *k, SDL_Rect q, const char *key, const char *label) {
    int px = ui_px(21), cw = kb_keychip(NULL, k->f, k->th, 0, 0, key), cy = q.y + q.h / 2;
    dk_tile(k, q);
    kb_keychip(k->r, k->f, k->th, q.x + 14, cy - ui_m()->keycap_h / 2, key);
    font_draw_ellipsis(k->f, k->r, label, q.x + 14 + cw + 12, kb_ty(cy, px), q.w - 40 - cw, px, FONT_SEMIBOLD, k->th->text);
}

void md_queue_render(app_ctx_t *ctx, SDL_Renderer *r, int is_music, int (*src)(int row), int total, int cur) {
    dk_t k = md_kit(ctx, r);
    md_page(&k, "Up next");
    if (total <= 0) { dk_empty(&k, (SDL_Rect){6, 70, 1012, 628}, "queue", "Nothing is waiting", "Play a song or a video and what comes after it is listed here."); return; }
    uq_t u = {src, NULL, is_music, cur, 0};
    u.q = media_session_queue(&u.qn);
    if (is_music) {
        head_key(&k, (SDL_Rect){440, 14, 110, 48}, "Clear", g_mui.queue_sel == -2);
        head_key(&k, (SDL_Rect){562, 14, 206, 48}, "Save as playlist", g_mui.queue_sel == -1);
    }
    md_list(&k, (SDL_Rect){12, 82, 756, DK_BOT - 82}, 74, total, g_mui.queue_sel < 0 ? -1 : g_mui.queue_sel, 0x700u + (unsigned)is_music, uq_row, &u);
    const SDL_Rect t = {782, 84, 236, 198};
    char n[12], of[24];
    dk_tile(&k, t);
    snprintf(n, sizeof(n), "%d", cur + 1);
    snprintf(of, sizeof(of), "of %d", total);
    float p = dots_text_w(n, 8.4f) > 200 ? 6.0f : 8.4f;
    dots_text(r, n, 900, 102 + (int)((8.4f - p) * 4), p, k.th->text, DOTS_CENTER);
    font_draw_center(k.f, r, of, 900, kb_ty(200, ui_px(20)), ui_px(20), FONT_MEDIUM, k.th->muted);
    int lit = total > 0 ? (cur + 1) * 36 / total : 0;
    if (lit < 1) lit = 1;
    dk_track(&k, 793, 222, 18, 2, 12.0f, (double)lit / 36.0, 0);
    const char *key[3] = {"A", "Y", "X"}, *lab[3] = {"Play", "Move", "Remove"};
    int nk = !is_music ? 1 : g_mui.queue_move ? 2 : g_mui.queue_sel < 0 ? 1 : 3;
    if (g_mui.queue_move) { lab[0] = "Put here"; key[1] = "B"; lab[1] = "Put back"; }
    else if (g_mui.queue_sel < 0) lab[0] = g_mui.queue_sel == -2 ? "Clear" : "Save";
    for (int i = 0; i < nk; ++i) left_key(&k, (SDL_Rect){782, 698 - (nk - i) * 67 + 11, 236, 56}, key[i], lab[i]);
}

const char *md_queue_hint(int is_music) {
    if (g_mui.queue_move) return "[Up/Down] Move";
    if (is_music && g_mui.queue_sel < 0) return "[Left/Right] Choose  [Down] Songs  [B] Close";
    return "[Up/Down] Choose  [Left/Right] 5 Rows  [B] Close";
}

/* ---- options ---- */

static const char *opt_pic(const char *l) {
    static const char *const P[][2] = {
        {"Info", "text"}, {"Up next", "list"}, {"Stop playback", "door"}, {"Add to playlist", "note"}, {"Favorite", "heart"}, {"Sleep timer", "glass"},
        {"Fullscreen visualiser", "full"}, {"Display", "wave"}, {"Equaliser", "bars"}, {"Crossfade", "swap"}, {"ReplayGain", "loud"}, {"Rescan", "back"},
        {"Subtitles", "text"}, {"Audio track", "loud"}, {"Repeat", "repeat"}, {"Speed", "ff"}, {"Aspect", "full"}, {"Save", "save"}};
    for (size_t i = 0; i < sizeof(P) / sizeof(P[0]); ++i) if (strncmp(l, P[i][0], strlen(P[i][0])) == 0) return P[i][1];
    return "";
}

static void opt_row(const dk_t *k, int i, SDL_Rect q, int foc, int last, void *u) {
    char val[64];
    int kind = 0;
    const char *l = media_option_row(i, val, sizeof(val), &kind);
    (void)u;
    if (strncmp(l, "Display", 7) == 0) snprintf(val, sizeof(val), "%s", md_display_name((int)media_display_mode_get()));
    dk_row_t w = {.label = l, .value = val, .pic = opt_pic(l), .go = kind == 1};
    dk_row(k, q, &w, foc, last);
}

void md_options(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r) {
    dk_t k = md_kit(ctx, r);
    int vid = media_session_tab() == MEDIA_TAB_VIDEO, n = media_options_count();
    md_page(&k, "Options");
    md_list(&k, (SDL_Rect){12, 82, 680, DK_BOT - 82}, ui_px(49), n, st->opt_sel, 0x710u + (unsigned)vid, opt_row, NULL);
    const SDL_Rect p = {700, 82, 312, vid ? 176 : 312};
    if (vid) md_video(&k, media_video_cur_path(), p, DK_R, k.th->bg); else md_cover(&k, -1, p, DK_R, k.th->bg);
    const char *t = vid ? media_video_title(-1) : media_session_status()->title;
    md_title_fit(&k, t && t[0] ? t : "Untitled", 706, p.y + p.h + 18, 306, DK_BOT - p.y - p.h - 24, 46, k.th->text);
}

const char *md_sheet_meta(void) {
    static char b[32];
    const media_sheet_state_t *s = &g_mui.sheet;
    const media_vsheet_t *v = media_vsheet_state();
    int at = 0, n = 0;
    if (v->kind != VSHEET_NONE) { at = v->sel; n = v->n + (v->kind == VSHEET_SUBS ? 1 + VS_VALUE_ROWS : 0); }
    else if (s->kind == MEDIA_SHEET_OPTIONS) { at = s->opt_sel; n = media_options_count(); }
    else if (s->kind == MEDIA_SHEET_SLEEP) { at = s->sleep_sel; n = SLEEP_COUNT; }
    else if (s->kind == MEDIA_SHEET_EQ) { at = s->eq_row; n = MEDIA_EQ_BANDS + 1; }
    else if (s->kind == MEDIA_SHEET_DISPLAY) { at = s->disp_zone ? DISP_COUNT + s->viz_sel : s->disp_sel; n = DISP_COUNT + VIZ_COUNT; }
    else if (s->kind == MEDIA_SHEET_INFO) {
        const media_info_row_t *rows;
        int c = media_info_rows(&rows), vis = md_info_rows();
        if (c <= vis) return NULL;
        snprintf(b, sizeof(b), "%d\xE2\x80\x93%d of %d", s->info_top + 1, s->info_top + vis < c ? s->info_top + vis : c, c);
        return b;
    }
    if (n <= 0) return NULL;
    snprintf(b, sizeof(b), "%d of %d", at + 1, n);
    return b;
}
