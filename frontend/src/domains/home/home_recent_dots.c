/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* History in the new look: what was opened last, and beside it today by the hour and how many (home_recent.c has the state). */
#include "domains/home/home_recent.h"
#include "core/dkit.h"
#include "core/kb_form.h"
#include "domains/media/media_session.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#define ROW_H ui_px(72)
#define LIST_Y 80

static const char *const NAME[HR_FILTERS] = {"All", "Games", "Music", "Videos", "Books", "Photos"};

#define HEAD_H ui_px(38)

/* Where row idx starts; with more than there are: where the list has to end. */
int hr_dots_row_y(const hr_row_t *rows, int idx) {
    int y = LIST_Y + 4;
    if (idx > HR_MAX_ROWS) return DK_BOT - 2;
    for (int i = hr_scroll; i < idx; ++i) y += rows[i].type == HR_ROW_HEAD ? HEAD_H : ROW_H + 4;
    return y;
}

static const char *pic_of(rec_cat_t c) {
    return c == REC_GAME ? "pad" : c == REC_MUSIC ? "note" : c == REC_VIDEO ? "tv" : c == REC_PHOTO ? "hill" : "book";
}

/* "2 h ago", "3 days ago". */
static void ago(time_t ts, char *o, size_t c) {
    long d = (long)(time(NULL) - ts);
    if (d < 60) snprintf(o, c, "Just now");
    else if (d < 3600) snprintf(o, c, "%ld min ago", d / 60);
    else if (d < 86400) snprintf(o, c, "%ld h ago", d / 3600);
    else if (d < 172800) snprintf(o, c, "Yesterday");
    else snprintf(o, c, "%ld days ago", d / 86400);
}

static void item(const dk_t *k, const hr_row_t *row, SDL_Rect q, int foc, int last) {
    const recent_item_t *it = hr_row_item(row);
    if (!it) return;
    int ses = row->type == HR_ROW_SESSION, flags = ses ? 0 : home_item_flags(row->idx), gone = flags & HR_GONE;
    int part = it->prog > 0 && it->prog < RECENTS_PROG_DONE && it->cat != REC_MUSIC;
    char sub[140], when[24];
    size_t n = 0;
    ago(it->ts, when, sizeof(when));
    if (gone) n = (size_t)snprintf(sub, sizeof(sub), "Not on the card any more");
    else n = (size_t)snprintf(sub, sizeof(sub), "%s", it->sub);
    if (!gone && part) snprintf(sub + n, sizeof(sub) - n, "%s%d%%", n ? ", " : "", it->prog / 10);
    else if (row->cont && !gone && it->cat == REC_GAME) snprintf(sub + n, sizeof(sub) - n, "%s", n ? ", goes on where you left it" : "Goes on where you left it");
    dk_row(k, q, &(dk_row_t){.label = it->title, .sub = sub, .value = ses ? (it->cat == REC_VIDEO ? "Video queue" : "Music queue") : when,
                             .pic = pic_of(it->cat), .off = gone, .live = ses && media_session_now_playing()}, foc, last);
}

/* What was opened today, by the hour, of the kind that is shown. */
static void today(const dk_t *k, const hr_row_t *rows, int n) {
    int v[24] = {0}, max = 3, any = 0, px = ui_px(19);
    time_t now = time(NULL);
    struct tm a, b;
    localtime_r(&now, &a);
    for (int i = 0; i < n; ++i) {
        const recent_item_t *it = rows[i].type == HR_ROW_ITEM ? hr_row_item(&rows[i]) : NULL;
        if (!it || !localtime_r(&it->ts, &b) || a.tm_yday != b.tm_yday || a.tm_year != b.tm_year) continue;
        if (++v[b.tm_hour] > max) max = v[b.tm_hour];
        any = 1;
    }
    dk_tile(k, (SDL_Rect){716, 83, 302, 308});
    font_draw_ellipsis(k->f, k->r, "Today by the hour", 736, kb_ty(114, px), 264, px, FONT_SEMIBOLD, k->th->text);
    dk_sky(k, 730, 150, v, 24, max, 10, 11.6f, -1);
    for (int h = 0; h < 24; h += 6) {
        char s[4];
        snprintf(s, sizeof(s), "%d", h);
        font_draw(k->f, k->r, s, 731 + (int)((float)h * 11.6f), kb_ty(286, 16), 16, FONT_MONO, k->th->muted);
    }
    dk_text(k, any ? "When each was opened last" : "Nothing opened today", 736, 320, 270, 18, 2, FONT_MEDIUM, k->th->muted);
}

static void how_many(const dk_t *k) {
    char s[16];
    dk_tile(k, (SDL_Rect){716, 403, 302, 295});
    snprintf(s, sizeof(s), "%d", hr_items);
    dots_text(k->r, s, 736, 424, 8, k->th->text, DOTS_LEFT);
    int y = 510 + dk_text(k, hr_items == 1 ? "thing in the list" : "things in the list", 736, 510, 270, 21, 1, FONT_MEDIUM, k->th->muted) + 12;
    dk_text(k, recents_paused() ? "Incognito is on: nothing new is remembered" : "Only you see this. Incognito in Settings stops it.", 736, y, 266, 18, (690 - y) / ui_px(24), FONT_MEDIUM, k->th->muted);
}

static void overlay(const dk_t *k, const recent_item_t *it) {
    char low[16], a[48], b[40];
    int i = 0;
    for (; NAME[hr_filter][i] && i < 15; ++i) low[i] = (char)(NAME[hr_filter][i] | 32);
    low[i] = '\0';
    if (hr_filter == HR_F_ALL) snprintf(low, sizeof(low), "whole");
    if (!hr_confirm) {
        snprintf(a, sizeof(a), "Clear the %s history", low);
        dk_menu(k, it ? it->title : "History", (const dk_row_t[]){{.label = "Remove from the list", .pic = "back"}, {.label = a, .pic = "bin", .danger = 1},
                                                                    {.label = "Show in Files", .pic = "folder", .go = 1}}, hr_sheet_count(it), hr_sheet_sel);
        return;
    }
    snprintf(a, sizeof(a), "Clear the %s history?", low);
    snprintf(b, sizeof(b), "Clear it");
    dk_ask(k, a, "Only this list is emptied. Your files, saves, playlists, bookmarks and reading places stay.", "Cancel", b, hr_confirm - 1, 1);
}

void home_recent_dots(app_ctx_t *ctx, SDL_Renderer *r, const hr_row_t *rows, int n) {
    dk_t k = {r, app_font(ctx), app_theme(ctx)};
    int over = hr_sheet || hr_confirm, h = ROW_H, px = ui_px(19);
    if (over) kb_focus_suppress(1);
    dk_tabs(&k, NAME, HR_FILTERS, hr_filter);
    if (n == 0) {
        char t[48];
        snprintf(t, sizeof(t), hr_filter == HR_F_ALL ? "Nothing opened yet" : "No %s yet", NAME[hr_filter]);
        if (hr_filter) t[3] = (char)(t[3] | 32);
        dk_empty(&k, (SDL_Rect){6, 76, 1012, 622}, "clock", t, recents_paused() ? "Incognito is on: nothing new is remembered."
                 : "Games, songs, films and books you open are kept here, newest first. Incognito in Settings stops it.");
    } else {
        for (int i = hr_scroll; i < n; ++i) {
            int y = hr_dots_row_y(rows, i), end = hr_dots_row_y(rows, HR_MAX_ROWS + 1);
            if (rows[i].type == HR_ROW_HEAD) {   /* what goes on comes first, whatever its time */
                if (y + HEAD_H < end) font_draw(k.f, r, rows[i].cont ? "Continue" : "Recent", 24, kb_ty(y + HEAD_H / 2, px), px, FONT_SEMIBOLD, k.th->muted);
                continue;
            }
            if (y + h > end) break;
            item(&k, &rows[i], (SDL_Rect){12, y, 690, h}, i == hr_sel, i == n - 1 || rows[i + 1].type == HR_ROW_HEAD || y + 2 * h + 4 > end);
        }
        today(&k, rows, n);
        how_many(&k);
    }
    if (!over) return;
    kb_focus_suppress(0);
    overlay(&k, n > 0 ? hr_row_item(&rows[hr_sel]) : NULL);
}

const char *hr_dots_hint(const char *h) {
    static hr_row_t rows[HR_MAX_ROWS];
    static char b[120];
    int n = hr_rows(rows);
    if (hr_confirm || hr_sheet ) return h;
    if (n == 0) return "[B] Home";
    hr_clamp(rows, n);
    const hr_row_t *w = &rows[hr_sel];
    const recent_item_t *it = hr_row_item(w);
    int ses = w->type == HR_ROW_SESSION, fl = ses ? 0 : home_item_flags(w->idx);
    if (!it || (fl & HR_GONE)) return "[Y] Options  [B] Home";
    snprintf(b, sizeof(b), "[A] %s  [Y] Options  [B] Home", hr_verb(it, fl, ses));
    return b;
}

const char *hr_dots_meta(void) {
    static hr_row_t rows[HR_MAX_ROWS];
    static char m[24];
    int n = hr_rows(rows);
    if (hr_sheet || hr_confirm || n < 1) return NULL;
    int at = 0, all = 0;
    for (int i = 0; i < n; ++i) if (rows[i].type != HR_ROW_HEAD) { ++all; at += i <= hr_sel; }
    snprintf(m, sizeof(m), "%d of %d", at ? at : 1, all);
    return m;
}
