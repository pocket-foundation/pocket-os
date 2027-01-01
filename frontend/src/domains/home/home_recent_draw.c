/* SPDX-License-Identifier: AGPL-3.0-only */
/* Recent activity rendering, Keybed style: filter tabs, "continue" and
 * "recent" sections of flat 72 px rows (icon box, title, context + time,
 * action verb), the Y options sheet and the non-destructive confirmation. */
#include "domains/home/home_recent.h"
#include "domains/media/media_session.h"
#include "core/draw.h"
#include "core/empty_state.h"
#include "core/kb.h"
#include "core/sprite.h"
#include "core/tabbar.h"
#include "core/types.h"
#include "core/kb_form.h"

#include <stdio.h>
#include <string.h>

#define MX 32
#define RW (SCREEN_W - 2 * MX)

static const char *const k_filters[HR_FILTERS] = {"All", "Games", "Music", "Videos", "Books", "Photos"};

static int cat_icon(rec_cat_t c) {
    switch (c) {
    case REC_GAME:  return ICON_GAMES;
    case REC_MUSIC: return ICON_MUSIC;
    case REC_VIDEO: return ICON_VIDEO;
    case REC_PHOTO: return ICON_PHOTOS;
    default:        return ICON_READER;
    }
}

const char *hr_verb(const recent_item_t *it, int flags, int session) {
    if (flags & HR_GONE) return "Unavailable";
    if (session && media_session_now_playing()) return "Open";   /* already playing: A shows the player */
    int part = it->prog > 0 && it->prog < RECENTS_PROG_DONE;
    switch (it->cat) {
    case REC_GAME:  return (flags & HR_RESUME) ? "Resume" : "Launch";
    case REC_MUSIC: return session ? "Resume" : "Play";
    case REC_VIDEO: return part ? "Resume" : "Watch";
    case REC_PHOTO: return "View";
    default:        return part ? "Continue" : "Read";
    }
}

/* Console ui row: 60 px icon tile, 28 / 22 px title and context, the verb on
 * the right; colours follow the sliding inverse plate (kb_focus_slide). */
static void con_item(app_ctx_t *ctx, SDL_Renderer *r, const recent_item_t *it, const hr_row_t *row, int flags,
                     int session, int y, int focused) {
    const theme_t *th = app_theme(ctx);
    const ui_metrics_t *m = ui_m();
    font_ctx_t *f = app_font(ctx);
    int h = HR_ITEM_H, cy = y + h / 2, inv = kb_row_focused(focused), gone = flags & HR_GONE;
    SDL_Color fg = kb_row_fg(th, focused), mu = kb_row_muted(th, focused);
    int tile = m->icon_tile;
    draw_rrect(r, MX + 20, cy - tile / 2, tile, tile, 16, inv ? th->inv_fg : th->surface_2);
    sprite_icon(r, cat_icon(it->cat), m->icon_px, MX + 20 + tile / 2, cy, inv ? th->inv_fill : gone ? th->muted : th->text);
    const char *v = hr_verb(it, flags, session);
    int vw = font_measure(f, v, m->secondary_px, FONT_SEMIBOLD);
    font_draw(f, r, v, MX + RW - 26 - vw, kb_ty(cy, m->secondary_px), m->secondary_px, FONT_SEMIBOLD, gone ? mu : fg);
    int part = it->prog > 0 && it->prog < RECENTS_PROG_DONE, right = 26 + vw + 24;
    if (row->cont && part) {
        kb_bar(r, MX + RW - right - 150, cy - 9, 150, 18, it->prog / 1000.0, inv ? th->inv_muted : th->surface_2,
               inv ? th->inv_fg : th->text);
        right += 150 + 24;
    }
    int tx = MX + 20 + tile + 20, tw = MX + RW - right - tx;
    char line[160], when[24];
    if (session) snprintf(when, sizeof(when), "%s", it->cat == REC_VIDEO ? "Video queue" : "Music queue");
    else recents_fmt_when(it->ts, when, sizeof(when));
    if (part && it->cat != REC_MUSIC) snprintf(line, sizeof(line), "%s%s%s \xC2\xB7 %d%%", it->sub, it->sub[0] ? " \xC2\xB7 " : "", when, it->prog / 10);
    else snprintf(line, sizeof(line), "%s%s%s", it->sub, it->sub[0] ? " \xC2\xB7 " : "", when);
    font_draw_ellipsis(f, r, it->title, tx, kb_ty(cy - m->primary_px / 2 - 2, m->primary_px), tw, m->primary_px, FONT_SEMIBOLD, fg);
    font_draw_ellipsis(f, r, line, tx, kb_ty(cy + m->meta_px / 2 + 10, m->meta_px), tw, m->meta_px, FONT_MEDIUM, mu);
}

static void render_item(app_ctx_t *ctx, SDL_Renderer *r, const hr_row_t *row, int y, int focused) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int n = 0, session = row->type == HR_ROW_SESSION;
    const recent_item_t *list = recents_list(&n);
    const recent_item_t *it = session ? hr_session_item() : &list[row->idx];
    if (!it) return;
    int flags = session ? 0 : home_item_flags(row->idx);
    if (ui_console()) { con_item(ctx, r, it, row, flags, session, y, focused); return; }
    if (focused) kb_focus_row(r, th, MX, y, RW, HR_ITEM_H);
    else draw_rrect(r, MX, y, RW, HR_ITEM_H, KB_R_ROW, th->surface);
    if (!kb_row_focused(focused)) draw_rrect(r, MX + 12, y + 12, 48, 48, 10, th->surface_2);
    sprite_icon(r, cat_icon(it->cat), 28, MX + 36, y + 36, (flags & HR_GONE) ? kb_row_muted(th, focused) : kb_row_fg(th, focused));

    const char *v = hr_verb(it, flags, session);
    int vw = font_measure(f, v, 16, FONT_SEMIBOLD);
    font_draw(f, r, v, MX + RW - 20 - vw, kb_ty(y + 36, 16), 16, FONT_SEMIBOLD,
              (flags & HR_GONE) ? kb_row_muted(th, focused) : kb_row_fg(th, focused));
    int part = it->prog > 0 && it->prog < RECENTS_PROG_DONE, right = 20 + vw + 24;
    if (row->cont && part) {   /* progress for resumable media */
        kb_progress(r, th, MX + RW - right - 140, y + 31, 140, it->prog / 1000.0);
        right += 140 + 24;
    }
    int tw = RW - 76 - right;
    font_draw_ellipsis(f, r, it->title, MX + 76, kb_ty(y + 26, 20), tw, 20, FONT_SEMIBOLD, kb_row_fg(th, focused));
    char line[160], when[24];
    if (session) snprintf(when, sizeof(when), "%s", it->cat == REC_VIDEO ? "Video queue" : "Music queue");
    else recents_fmt_when(it->ts, when, sizeof(when));
    if (part && it->cat != REC_MUSIC) snprintf(line, sizeof(line), "%s%s%s \xC2\xB7 %d%%", it->sub, it->sub[0] ? " \xC2\xB7 " : "", when, it->prog / 10);
    else snprintf(line, sizeof(line), "%s%s%s", it->sub, it->sub[0] ? " \xC2\xB7 " : "", when);
    font_draw_ellipsis(f, r, line, MX + 76, kb_ty(y + 50, 16), tw, 16, FONT_REGULAR, kb_row_muted(th, focused));
}

static void render_sheet(app_ctx_t *ctx, SDL_Renderer *r, const recent_item_t *it, int dy) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int con = m->console, rh = con ? m->sheet_row_h : 60, rp = rh + (con ? 10 : 8), tp = con ? m->title_px - 8 : 22;
    int sn = hr_sheet_count(it), w = con ? 760 : 560, top = con ? 96 : 80, h = top + (con ? 14 : 32) + sn * rp;
    int x = (SCREEN_W - w) / 2, y = (KB_CONTENT_H - h) / 2 + dy, lp = ui_label_px();
    kb_panel(r, th, x, y, w, h);
    font_draw_ellipsis(f, r, it ? it->title : "Recent activity", x + 28, kb_ty(y + (con ? 52 : 44), tp), w - 56, tp,
                       FONT_SEMIBOLD, th->text);
    char clear[48];
    snprintf(clear, sizeof(clear), hr_filter == HR_F_ALL ? "Clear all history" : "Clear %s history", k_filters[hr_filter]);
    const char *lbl[3] = {"Remove from history", clear, "Show in files"};
    for (int i = 0; i < sn; ++i) {
        int ry = y + top + i * rp, foc = i == hr_sheet_sel;
        kb_list_row(r, th, x + 20, ry, w - 40, rh, foc);
        font_draw(f, r, lbl[i], x + (con ? 44 : 40), kb_ty(ry + rh / 2, lp), lp, FONT_MEDIUM, kb_row_fg(th, foc));
    }
}

static void render_confirm(app_ctx_t *ctx, SDL_Renderer *r, int dy) {
    int con = ui_console(), w = con ? 820 : 680;
    SDL_Rect box = {ui_centre_x(w), (con ? 170 : 188) + dy, w, con ? 400 : 340};   /* same place as the power dialogs */
    char title[64], go[40];
    if (hr_filter == HR_F_ALL) { snprintf(title, sizeof(title), "Clear all history?"); snprintf(go, sizeof(go), "Clear all history"); }
    else { snprintf(title, sizeof(title), "Clear %s history?", k_filters[hr_filter]); snprintf(go, sizeof(go), "Clear %s", k_filters[hr_filter]); }
    kb_confirm(r, app_font(ctx), app_theme(ctx), box, title,
               "Removes entries from recent activity only. Your media files, game saves, save states, "
               "playlists, bookmarks and reading progress are not deleted.", go, hr_confirm - 1);
}

void home_recent_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    static hr_row_t rows[HR_MAX_ROWS];
    int n = hr_rows(rows);
    hr_clamp(rows, n);
    if (ui_dots()) { home_recent_dots(ctx, r, rows, n); return; }
    int overlay = hr_sheet || hr_confirm;
    if (overlay) kb_focus_suppress(1);

    tabbar_item_t tabs[HR_FILTERS];
    for (int i = 0; i < HR_FILTERS; ++i) tabs[i] = (tabbar_item_t){k_filters[i], -1};
    int items = hr_items;
    char meta[48];
    if (recents_paused()) snprintf(meta, sizeof(meta), "Incognito \xC2\xB7 paused");
    else snprintf(meta, sizeof(meta), "%d %s", items, items == 1 ? "item" : "items");
    tabbar_render(r, f, th, TOPBAR_H, TABBAR_TOP, tabs, HR_FILTERS, hr_filter, meta);

    if (n == 0) {
        char title[64];
        if (hr_filter == HR_F_ALL) snprintf(title, sizeof(title), "No recent activity yet");
        else snprintf(title, sizeof(title), "No %s activity yet", k_filters[hr_filter]);
        empty_state_t es = {PH_LIST, title, recents_paused() ? "Incognito is on: nothing new is recorded."
                            : "Games, music, videos and books you open appear here.", NULL, NULL};
        empty_state_render(r, f, th, MX, HR_LIST_Y, RW, HR_LIST_BOTTOM - HR_LIST_Y, &es);
    }
    if (ui_console() && n > 0) {   /* backgrounds, then the plate, then the contents */
        static kb_slide_t slide;
        for (int i = hr_scroll; i < n; ++i) {
            int y = hr_row_y(rows, n, i);
            if (y + (rows[i].type == HR_ROW_HEAD ? HR_HEAD_H : HR_ITEM_H) > HR_LIST_BOTTOM) break;
            if (rows[i].type != HR_ROW_HEAD) kb_row(r, th, MX, y, RW, HR_ITEM_H, 0);
        }
        kb_focus_slide(r, th, &slide, MX, hr_row_y(rows, n, hr_sel), RW, HR_ITEM_H);
    }
    for (int i = hr_scroll; i < n; ++i) {
        int y = hr_row_y(rows, n, i);
        if (y + (rows[i].type == HR_ROW_HEAD ? HR_HEAD_H : HR_ITEM_H) > HR_LIST_BOTTOM) break;
        if (rows[i].type == HR_ROW_HEAD) kb_section_label(r, f, th, MX + (ui_console() ? 8 : 0), y + (ui_console() ? 10 : 6), RW - (ui_console() ? 16 : 0), rows[i].cont ? "Continue" : "Recent",
                                                         rows[i].cont ? "Pick up where you left off" : NULL);
        else render_item(ctx, r, &rows[i], y, i == hr_sel);
    }
    if (overlay) kb_focus_suppress(0);
    static kb_sheet_t sh_mo, cf_mo;   /* rise on open (MO_SHEET) */
    int sdy = kb_sheet_dy(&sh_mo, hr_sheet && !hr_confirm), cdy = kb_sheet_dy(&cf_mo, hr_confirm);
    if (hr_sheet && !hr_confirm) {
        int cnt = 0;
        const recent_item_t *list = recents_list(&cnt);
        const hr_row_t *cur = n > 0 ? &rows[hr_sel] : NULL;
        render_sheet(ctx, r, !cur ? NULL : cur->type == HR_ROW_SESSION ? hr_session_item() : &list[cur->idx], sdy);
    }
    if (hr_confirm) render_confirm(ctx, r, cdy);
}

const char *home_recent_hint(void) {
    if (hr_confirm) return "[Left/Right] Choose  [A] OK  [B] Cancel";
    if (hr_sheet) return "[Up/Down] Choose  [A] OK  [B] Close";
    static hr_row_t rows[HR_MAX_ROWS];
    if (hr_rows(rows) == 0) return "[L1/R1] Filter  [B] Home";   /* B closes the list onto Home */
    return "[L1/R1] Filter  [A] Open  [Y] Options  [B] Home";
}
