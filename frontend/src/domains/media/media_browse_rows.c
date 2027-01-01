/* SPDX-License-Identifier: AGPL-3.0-only */
/* Media library rows, letter rail and mini display for both interfaces.
 * Modern ui (Keybed S.lib): eight 60 px single-line rows with columns.
 * Console ui (Roomy mlib): 100 px surface rows, a 64 px cover or icon tile,
 * title over a sub line, value on the right; 4-5 rows per page. */
#include "domains/media/media_browse_priv.h"
#include "domains/media/media_library.h"
#include "domains/media/media_ui.h"
#include "domains/media/media_dots.h"
#include "core/icons.h"
#include "core/sprite.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

#define LX 32

void mb_layout(mb_layout_t *L) {
    const char *np = media_session_now_title();   /* no mini player: the list takes its space */
    int mini = np && np[0] && !media_session_now_stopped();
    if (!ui_console()) {
        L->x = LX; L->y = 142; L->row_h = 60; L->gap = 0; L->rows = BR_ROWS; L->h = BR_ROWS * 60;
        L->mini_y = 634; L->mini_h = 60; L->bot = mini ? L->mini_y - 12 : ui_content_bot() - 12;
        return;
    }
    const ui_metrics_t *m = ui_m();
    /* rows with breathing room; the list runs to the mini player so the next row
     * peeks in, cut by the clip (user request: room over count, with a peek) */
    L->x = LX; L->y = KB_TABS_Y + m->tabs_h + 12; L->row_h = ui_px(88); L->gap = 10;
    L->mini_h = 72; L->mini_y = ui_content_bot() - 10 - L->mini_h;
    L->bot = mini ? L->mini_y - 12 : ui_content_bot() - 10;
    L->rows = ui_rows_fit(L->bot - L->y, L->row_h, L->gap);
    L->h = L->bot - L->y;   /* whole rows for paging, the rest is the peek */
}

int media_browse_rows(void) { if (ui_dots()) return md_rows(); mb_layout_t L; mb_layout(&L); return L.rows; }

/* An open album, artist or playlist and the video lists are a page: a details
 * panel on the left, the rows beside it. The albums tab is a wall of covers. */
int mb_mode(const browse_view_t *v) {
    if (v->kind == BV_VIDEOS || (v->kind == BV_TRACKS && v->drill_name)) return ML_PAGE;
    if (v->is_music && v->kind == BV_GROUPS && v->tab == MTAB_ALBUMS) return ML_WALL;
    return ML_LIST;
}

SDL_Color mb_glass(const theme_t *th) {
    SDL_Color s = th->surface, b = th->bg;
    return (SDL_Color){(Uint8)((s.r * s.a + b.r * (255 - s.a)) / 255), (Uint8)((s.g * s.a + b.g * (255 - s.a)) / 255),
                       (Uint8)((s.b * s.a + b.b * (255 - s.a)) / 255), 255};
}

void mb_page_geo(int *px, int *pw, int *lx, int *lw) {
    *px = LX; *pw = ui_console() ? 352 : 236;
    *lx = *px + *pw + (ui_console() ? 24 : 16); *lw = LX + 960 - *lx;
}

/* A video's picture fitted whole in a w x h box on the display mat, or the
 * flat stand-in tile; `prog` (permille, <= 0 none) draws the watched part
 * along the bottom edge. mask = the colour behind the box (rounds the corners). */
void mb_video_pic(SDL_Renderer *r, const theme_t *th, const char *path, int x, int y, int w, int h, int prog,
                  SDL_Color mask) {
    int tw = 0, t_h = 0, big = w > 160, bar = big ? 8 : ui_console() ? 6 : 4;
    SDL_Texture *t = media_vthumb(r, path, &tw, &t_h);
    if (t && tw > 0 && t_h > 0) {
        draw_rect(r, x, y, w, h, th->display_bg);
        int dw = w, dh = (int)((long)t_h * w / tw);
        if (dh > h) { dh = h; dw = (int)((long)tw * h / t_h); }
        SDL_Rect dst = {x + (w - dw) / 2, y + (h - dh) / 2, dw, dh};
        SDL_RenderCopy(r, t, NULL, &dst);
    } else {
        draw_rect(r, x, y, w, h, ui_console() ? th->surface_2 : th->track);
        sprite_icon(r, ICON_VIDEO, big ? 32 : 24, x + w / 2, y + h / 2, th->muted);
    }
    if (prog > 0) {
        draw_rect(r, x, y + h - bar, w, bar, th->display_line);
        draw_rect(r, x, y + h - bar, (int)((long)w * prog / 1000), bar, th->play);
    }
    if (big) draw_ring(r, x - 8, y - 8, w + 16, h + 16, 18, 8, mask);
    else draw_ring(r, x - 4, y - 4, w + 8, h + 8, 10, 4, mask);
}

static const char *ext_of(const char *name) {
    const char *d = strrchr(name, '.');
    return (d && d[1]) ? d + 1 : "";
}

/* ---- modern ui: the Keybed single-line row ---- */

static void m_index(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int n, int playing) {
    if (playing) { kb_play_marker(r, th, x + 28, y + 18); return; }
    char b[12]; snprintf(b, sizeof(b), "%d", n);
    font_draw_tnum_right(f, r, b, x + 54, kb_ty(y + 30, 16), 16, FONT_MEDIUM, th->muted);
}

/* 44 px cover in the number's place; the play marker sits on its corner. */
static void m_thumb(SDL_Renderer *r, const theme_t *th, int lib_idx, int x, int y, int foc, int playing) {
    SDL_Texture *art = lib_idx >= 0 ? media_art_lib(r, lib_idx, MEDIA_ART_THUMB) : NULL;
    if (art) media_cover_tex(r, art, x + 16, y + 8, 44, foc ? th->focus_fill : th->bg);
    else media_thumb_blank(r, th, x + 16, y + 8, 44);
    if (playing) kb_play_marker(r, th, x + 40, y + 32);
}

static void m_text(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w, const char *t) {
    font_draw_ellipsis(f, r, t, x, kb_ty(y + 30, 21), w, 21, FONT_SEMIBOLD, th->text);
}

static void m_sub(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w, const char *t,
                  int px, int style) {
    font_draw_ellipsis(f, r, t, x, kb_ty(y + 30, px), w, px, style, th->muted);
}

/* A file row's name: videos without the extension, as on the All tab (the type is beside it). */
static const char *file_name(const browse_view_t *v, const fentry_t *e, char *buf, size_t cap) {
    if (e->kind == FE_UP) return "Parent folder";
    if (v->is_music || e->kind != FE_FILE) return e->name;
    snprintf(buf, cap, "%s", e->name);
    char *d = strrchr(buf, '.');
    if (d && d != buf) *d = '\0';
    return buf;
}

static void modern_row(const browse_view_t *v, SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int row,
                       int x, int y, int w, int foc) {
    const music_status_t *ms = media_session_status();
    const media_player_prefs_t *pr = media_prefs_get();
    int tcnt = 0; const music_track_t *tr = media_session_tracks(&tcnt);
    int rx = x + w, tx = x + 76;
    /* title, a muted column after it, the time at the right edge */
    int avail = w - 76 - 16 - 72, sw = avail * 36 / 100, tw = avail - sw - 16, sx = tx + tw + 16;
    int album_page = v->tab == MTAB_ALBUMS && v->drill_name;
    char b[300], low[64];
    theme_t on_plate = kb_row_theme(th, foc);   /* the focused row is the inverse plate */
    th = &on_plate;
    if (v->kind == BV_TRACKS && v->map[row] < 0) {   /* a playlist's video, or an unavailable item */
        int vid = v->map[row] <= -2;
        m_index(r, f, th, x, y, row + 1, 0);
        font_draw_ellipsis(f, r, media_playlist_missing(v->pl, mb_row_pos(v, row)), tx, kb_ty(y + 30, 21), tw, 21,
                           FONT_SEMIBOLD, vid ? th->text : th->muted);
        m_sub(r, f, th, sx, y, sw + 72, vid ? "Video" : "Unavailable \xC2\xB7 file not found", 18, FONT_REGULAR);
        if (v->move_from >= 0 && row == v->move_at) font_draw_right(f, r, "Moving", rx - 16, kb_ty(y + 30, 18), 18, FONT_SEMIBOLD, th->accent_ink);
    } else if (v->kind == BV_TRACKS) {
        int idx = v->map[row], playing = idx == media_session_lib_index() && ms->title[0];
        if (album_page) m_index(r, f, th, x, y, tr[idx].track > 0 ? tr[idx].track : row + 1, playing);
        else m_thumb(r, th, idx, x, y, foc, playing);
        int by_album = v->tab == MTAB_ARTISTS && v->drill_name;
        const char *sub = by_album ? tr[idx].album : tr[idx].artist;
        /* an album's own artist is in the panel: only a guest's name is news */
        if (album_page && strcmp(sub, mb_artist_of(&tr[idx])) == 0) { tw += sw + 16; sub = NULL; }
        m_text(r, f, th, tx, y, tw, tr[idx].title[0] ? tr[idx].title : "Untitled");
        if (sub) m_sub(r, f, th, sx, y, sw, sub[0] ? sub : (by_album ? "Unknown album" : "Unknown artist"), 18, FONT_REGULAR);
        media_fmt_short(tr[idx].dur_sec, b, sizeof(b));
        if (v->move_from >= 0 && row == v->move_at) font_draw_right(f, r, "Moving", rx - 16, kb_ty(y + 30, 18), 18, FONT_SEMIBOLD, th->accent_ink);
        else if (b[0] != '-') font_draw_tnum_right(f, r, b, rx - 16, kb_ty(y + 30, 18), 18, FONT_MEDIUM, th->text);
    } else if (v->kind == BV_GROUPS) {
        const browse_group_t *g = &v->groups[row];
        if (g->count < 0) snprintf(b, sizeof(b), "%s", g->sub);
        else snprintf(b, sizeof(b), "%d %s", g->count, g->count == 1 ? "song" : "songs");
        if (g->count < 0) sprite_icon(r, ICON_PLUS, 24, x + 38, y + 30, th->text);   /* "new playlist…" */
        else if (v->tab == MTAB_PLAYLISTS && g->first < 0) sprite_icon(r, row == PLG_LIKED ? ICON_STAR : ICON_LIST, 24, x + 38, y + 30, th->muted);
        else m_thumb(r, th, g->first, x, y, foc, 0);
        m_text(r, f, th, tx, y, w - 76 - 300, g->name);
        if (g->count < 0) m_sub(r, f, th, rx - 300, y, 284, b, 18, FONT_REGULAR);
        else {
            font_draw_tnum_right(f, r, b, rx - 52, kb_ty(y + 30, 18), 18, FONT_REGULAR, th->muted);
            icon_chevron_right(r, rx - 26, y + 30, 12, th->muted);
        }
    } else if (v->kind == BV_VIDEOS) {
        int idx = v->map[row], playing = media_session_video_active() && idx == pr->video_idx;
        mb_video_pic(r, th, media_lib_video_path(idx), x + 12, y + 8, 78, 44, media_lib_video_prog(idx),
                     foc ? th->focus_fill : th->bg);
        if (playing) kb_play_marker(r, th, x + 66, y + 32);
        kb_copy(low, sizeof(low), media_video_meta(idx));
        int mw = font_draw_right(f, r, low, rx - 16, kb_ty(y + 30, 16), 16, FONT_MEDIUM, th->muted);
        m_text(r, f, th, x + 106, y, w - 106 - mw - 40, media_video_title(idx));
    } else {
        const fentry_t *e = &v->entries[row];
        int ic = e->kind != FE_FILE ? ICON_FILES : (v->is_music ? ICON_MUSIC : ICON_VIDEO);
        sprite_icon(r, ic, 24, x + 38, y + 30, th->muted);
        m_text(r, f, th, tx, y, w - 76 - 200, file_name(v, e, b, sizeof(b)));
        if (e->kind == FE_FILE) kb_upper(low, sizeof(low), ext_of(e->name));
        else snprintf(low, sizeof(low), "Folder");
        m_sub(r, f, th, rx - 160, y, 100, low, 16, FONT_MEDIUM);
        if (e->kind != FE_FILE) icon_chevron_right(r, rx - 26, y + 30, 12, th->muted);
    }
}

/* ---- console ui: two-line 100 px row ---- */

static void c_cover(SDL_Renderer *r, const theme_t *th, int lib_idx, int x, int y, int sz, int foc) {
    SDL_Texture *art = lib_idx >= 0 ? media_art_lib(r, lib_idx, MEDIA_ART_THUMB) : NULL;
    SDL_Color mask = kb_row_focused(foc) ? th->inv_fill : th->surface;
    if (art) media_cover_tex(r, art, x, y, sz, mask);
    else media_thumb_blank(r, th, x, y, sz);
}

static void console_row(const browse_view_t *v, SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int row,
                        int x, int y, int w, int h, int foc) {
    const ui_metrics_t *m = ui_m();
    const music_status_t *ms = media_session_status();
    const media_player_prefs_t *pr = media_prefs_get();
    int tcnt = 0; const music_track_t *tr = media_session_tracks(&tcnt);
    SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
    int tile = m->icon_tile + 4, tx = x + m->row_pad + tile + 20, right = x + w - m->row_pad;
    int ty = y + (h - tile) / 2, cy = y + h / 2, playing = 0, chevron = 0, icon = -1, cover = -2, num = 0, vid_idx = -1;
    char title[300], sub[300], val[32] = "", low[64];
    if (v->kind == BV_TRACKS && v->map[row] < 0) {   /* a playlist's video, or an unavailable item */
        int vid = v->map[row] <= -2;
        icon = vid ? ICON_VIDEO : ICON_MUSIC;
        snprintf(title, sizeof(title), "%s", media_playlist_missing(v->pl, mb_row_pos(v, row)));
        snprintf(sub, sizeof(sub), "%s", vid ? "Video" : "Unavailable \xC2\xB7 file not found");
        if (!vid) fg = mu;
    } else if (v->kind == BV_TRACKS) {
        int idx = v->map[row];
        playing = idx == media_session_lib_index() && ms->title[0];
        cover = idx;
        if (v->tab == MTAB_ALBUMS && v->drill_name) num = tr[idx].track > 0 ? tr[idx].track : row + 1;   /* the panel has the cover */
        snprintf(title, sizeof(title), "%s", tr[idx].title[0] ? tr[idx].title : "Untitled");
        int by_album = v->tab == MTAB_ARTISTS && v->drill_name;
        const char *s = by_album ? tr[idx].album : tr[idx].artist;
        if (!s[0]) s = by_album ? "Unknown album" : "Unknown artist";
        if (!by_album && !v->drill_name && tr[idx].album[0]) snprintf(sub, sizeof(sub), "%s \xC2\xB7 %s", s, tr[idx].album);
        else snprintf(sub, sizeof(sub), "%s", s);
        media_fmt_short(tr[idx].dur_sec, val, sizeof(val));
    } else if (v->kind == BV_GROUPS) {
        const browse_group_t *g = &v->groups[row];
        snprintf(title, sizeof(title), "%s", g->name);
        if (g->count < 0) snprintf(sub, sizeof(sub), "%s", g->sub);
        else if (v->tab == MTAB_ALBUMS && g->sub[0])
            snprintf(sub, sizeof(sub), "%s \xC2\xB7 %d %s", g->sub, g->count, g->count == 1 ? "song" : "songs");
        else snprintf(sub, sizeof(sub), "%d %s", g->count, g->count == 1 ? "song" : "songs");
        if (v->tab == MTAB_PLAYLISTS) icon = g->count < 0 ? ICON_PLUS : row == PLG_LIKED ? ICON_STAR : ICON_LIST;
        else cover = g->first;
        chevron = g->count >= 0;
    } else if (v->kind == BV_VIDEOS) {
        int idx = v->map[row];
        playing = media_session_video_active() && idx == pr->video_idx;
        vid_idx = idx;
        snprintf(title, sizeof(title), "%s", media_video_title(idx));
        kb_copy(sub, sizeof(sub), media_video_meta(idx));
        (void)low;
    } else {
        const fentry_t *e = &v->entries[row];
        icon = e->kind != FE_FILE ? ICON_FILES : (v->is_music ? ICON_MUSIC : ICON_VIDEO);
        const char *nm = file_name(v, e, title, sizeof(title));
        if (nm != title) snprintf(title, sizeof(title), "%s", nm);
        if (e->kind == FE_FILE) kb_upper(sub, sizeof(sub), ext_of(e->name));
        else snprintf(sub, sizeof(sub), "%s", e->kind == FE_UP ? "Go up one level" : "Folder");
        chevron = e->kind != FE_FILE;
    }
    if (vid_idx >= 0) {   /* a 16 : 9 picture in place of the square tile */
        int pw = tile * 16 / 9;
        mb_video_pic(r, th, media_lib_video_path(vid_idx), x + m->row_pad - 6, ty, pw, tile, media_lib_video_prog(vid_idx),
                     kb_row_focused(foc) ? th->inv_fill : th->surface);
        tx += pw - tile - 6; tile = pw - 6;
    } else if (num > 0 && !playing) {
        char nb[12]; snprintf(nb, sizeof(nb), "%d", num);
        font_draw_tnum(f, r, nb, x + m->row_pad + (tile - font_measure_tnum(f, nb, m->secondary_px, FONT_MEDIUM)) / 2,
                       kb_ty(cy, m->secondary_px), m->secondary_px, FONT_MEDIUM, mu);
    } else if (num > 0) kb_play_marker(r, th, x + m->row_pad + tile / 2 - 12, cy - 12);
    else if (icon >= 0) media_icon_tile(r, th, icon, x + m->row_pad + 2, y + (h - m->icon_tile) / 2, foc);
    else c_cover(r, th, cover, x + m->row_pad, ty, tile, foc);
    if (playing && num <= 0) kb_play_marker(r, th, x + m->row_pad + tile - 16, ty + tile - 16);
    if (chevron) { icon_chevron_right(r, right - 8, cy, 14, mu); right -= 34; }
    if (v->move_from >= 0 && row == v->move_at && v->kind == BV_TRACKS)
        right -= font_draw_right(f, r, "Moving", right, kb_ty(cy, m->secondary_px), m->secondary_px, FONT_SEMIBOLD,
                                 kb_row_focused(foc) ? th->inv_fg : th->accent_ink) + 24;
    else if (val[0] && val[0] != '-')
        right -= font_draw_tnum_right(f, r, val, right, kb_ty(cy, m->secondary_px), m->secondary_px, FONT_MEDIUM, fg) + 24;
    int lh = m->primary_px / 2 + m->secondary_px / 2 + 6;
    font_draw_ellipsis(f, r, title, tx, kb_ty(cy - lh / 2 - 2, m->primary_px), right - tx, m->primary_px, FONT_SEMIBOLD, fg);
    font_draw_ellipsis(f, r, sub, tx, kb_ty(cy + lh / 2 + 2, m->secondary_px), right - tx, m->secondary_px,
                       FONT_REGULAR, mu);
}

void mb_draw_row(app_ctx_t *ctx, SDL_Renderer *r, int row, int x, int y, int w, int h, int foc, void *u) {
    const browse_view_t *v = u;
    if (ui_console()) console_row(v, r, app_font(ctx), app_theme(ctx), row, x, y, w, h, foc);
    else modern_row(v, r, app_font(ctx), app_theme(ctx), row, x, y, w, foc);
}

/* Letter rail (L2 / R2 jumps): 2 columns x 14 rows beside the list; letters
 * with items in text, empty ones muted, the cursor's letter inverse. '#'
 * (digits, symbols and non-Latin titles such as CJK) comes last. */
void mb_draw_rail(const browse_view_t *v, SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int h) {
    int tcnt = 0; const music_track_t *tr = media_session_tracks(&tcnt);
    int has[27] = {0};
    for (int i = 0; i < v->cnt; ++i) {
        char c = media_browse_letter(tr[v->map[i]].title);
        has[c == '#' ? 26 : c - 'A'] = 1;
    }
    char cur = v->cnt > 0 ? media_browse_letter(tr[v->map[*v->sel]].title) : 0;
    int con = ui_console(), cw = con ? 36 : 32, ch = con ? h / 14 : 34, px = con ? ui_m()->meta_px : 18;
    if (con && px > ch * 3 / 4) px = ch * 3 / 4 < 20 ? 20 : ch * 3 / 4;   /* large text: keep 14 rows apart */
    static const char *rail = "ABCDEFGHIJKLMNOPQRSTUVWXYZ#";   /* '#' last: songs sort it after Z */
    for (int i = 0; i < 27; ++i) {
        int cx = x + (i % 2) * cw + cw / 2, cy = y + (i / 2) * ch + ch / 2;
        char s[2] = {rail[i] == '#' ? '#' : (char)(rail[i] - 'A' + 'a'), 0};
        SDL_Color c = has[i] ? th->text : th->muted;
        if (rail[i] == cur) {
            if (con) draw_rrect(r, cx - cw / 2 + 2, cy - ch / 2 + 1, cw - 4, ch - 2, 9, th->surface_2);
            else draw_rrect(r, cx - 14, cy - 15, 28, 30, 9, th->surface_2);   /* the letter in view: tonal, not the plate */
            c = th->text;
        }
        font_draw_center(f, r, s, cx, kb_ty(cy, px), px, has[i] ? FONT_SEMIBOLD : FONT_REGULAR, c);
    }
}

/* Mini display of the session: play state, title, artist, progress, time and
 * the SELECT chip (SELECT opens the player; B there comes back here). */
void mb_draw_mini(SDL_Renderer *r, font_ctx_t *f, const theme_t *th) {
    const char *title = media_session_now_title();
    if (!title || !title[0] || media_session_now_stopped()) return;   /* stopped is not "now playing" */
    mb_layout_t L; mb_layout(&L);
    int vid = media_session_video_active();
    const music_status_t *ms = media_session_status(); const media_player_prefs_t *pr = media_prefs_get();
    int pos = vid ? pr->video_pos_sec : ms->pos_sec, dur = vid ? media_video_dur(-1) : ms->dur_sec;
    int playing = media_session_now_playing(), con = ui_console();
    const int y = L.mini_y, h = L.mini_h, cy = y + h / 2;
    const int tpx = con ? 24 : 20, spx = con ? 20 : 16, mpx = con ? 20 : 18, bh = con ? 12 : 10;
    theme_t d = *th;   /* the key chip in the display palette (as in fullscreen) */
    d.surface = d.surface_2 = th->display_line; d.text = th->display_ink; d.bg = th->display_bg;
    const int cw = kb_keychip(NULL, f, &d, 0, 0, "SELECT"), kx = LX + 960 - 16 - cw;
    const int bx = LX + (con ? 610 : 590), bw = (con ? 200 : 220) - cw - 24;
    kb_display(r, th, LX, y, 960, h);
    kb_keychip(r, f, &d, kx, cy - ui_m()->keycap_h / 2, "SELECT");
    sprite_glyph(r, playing ? GLYPH_PLAY : GLYPH_PAUSE, con ? 28 : 24, LX + 30, cy, playing ? th->display_yellow : th->display_muted);
    font_draw_ellipsis(f, r, title, LX + 60, kb_ty(cy, tpx), con ? 340 : 330, tpx, FONT_SEMIBOLD, th->display_ink);
    font_draw_ellipsis(f, r, vid ? media_video_meta(-1) : ms->artist, LX + (con ? 420 : 404), kb_ty(cy, spx),
                       con ? 170 : 170, spx, FONT_MEDIUM, th->display_muted);
    draw_rrect(r, bx, cy - bh / 2, bw, bh, bh / 2, th->display_line);
    int fw = dur > 0 ? (int)(((long long)(pos < 0 ? 0 : pos) * bw) / dur) : 0;
    if (fw > bw) fw = bw;
    if (fw > 0) draw_rrect(r, bx, cy - bh / 2, fw < bh ? bh : fw, bh, bh / 2, th->display_ink);
    char t[16]; media_fmt_time(pos, t, sizeof(t));
    font_draw_tnum_right(f, r, t, kx - 16, kb_ty(cy, mpx), mpx, FONT_MEDIUM, th->display_ink);
}
