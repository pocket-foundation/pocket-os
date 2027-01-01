/* SPDX-License-Identifier: AGPL-3.0-only */
/* Recent activity (REQ §13.5, docs/ux/02 §6): a "continue" section (items
 * with a real resume point: a game's auto save, a video or book stopped part
 * way, the music queue) above the full "recent" history. Y opens options:
 * remove one entry (at once, with a toast: nothing but the entry goes) or
 * clear a filter (behind the shared destructive confirmation, cancel focused).
 * History only: files, saves and positions stay. */
#define _POSIX_C_SOURCE 200809L
#include "domains/home/home_recent.h"
#include "domains/home/home_screen.h"
#include "domains/media/media_session.h"
#include "core/open_request.h"
#include "core/prefs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

int hr_active, hr_filter, hr_sel, hr_scroll, hr_sheet, hr_sheet_sel, hr_confirm, hr_items;

static unsigned char g_flags[RECENTS_MAX];
static unsigned      g_flags_rev;
static recent_item_t g_session;   /* the music queue as a "continue" row */
/* "remove" / "clear history" on the queue row hides it until another song is
 * current (user decision 2026-12-13); playback and the queue are untouched. */
static char g_session_hidden[128];

/* Auto save written by the games domain: <files root>/states/<system>/<stem>.state.auto */
static int game_resumable(const char *rom) {
    if (!rom[0] || !prefs_get()->game_resume) return 0;
    const char *base = getenv("POCKET_FILES_ROOT");
    if (!base || !base[0]) base = "/tmp/pocketos";
    const char *sl = strrchr(rom, '/');
    if (!sl || sl == rom) return 0;
    const char *ps = sl - 1;
    while (ps > rom && *ps != '/') --ps;
    char sys[96], stem[192], p[640];
    snprintf(sys, sizeof(sys), "%.*s", (int)(sl - ps - 1), ps + 1);
    snprintf(stem, sizeof(stem), "%s", sl + 1);
    char *dot = strrchr(stem, '.');
    if (dot && dot != stem) *dot = '\0';
    snprintf(p, sizeof(p), "%.300s/states/%.90s/%.190s.state.auto", base, sys, stem);
    struct stat st;
    return stat(p, &st) == 0 && S_ISREG(st.st_mode);
}

void home_recent_refresh(void) {
    int n = 0;
    const recent_item_t *it = recents_list(&n);
    for (int i = 0; i < n; ++i) {
        struct stat st;
        int f = 0;
        if (it[i].path[0] && stat(it[i].path, &st) != 0) f |= HR_GONE;
        else if (it[i].cat == REC_GAME) f |= game_resumable(it[i].path) ? HR_RESUME : 0;
        else if (it[i].prog > 0 && it[i].prog < RECENTS_PROG_DONE &&
                 ((it[i].cat == REC_VIDEO && !prefs_get()->video_resume) || it[i].cat == REC_BOOK || it[i].cat == REC_COMIC))
            f |= HR_RESUME;   /* video: only while settings > games & apps > videos start: where you stopped */
        g_flags[i] = (unsigned char)f;
    }
    g_flags_rev = recents_rev();
}

int home_item_flags(int idx) {
    if (g_flags_rev != recents_rev()) home_recent_refresh();
    return (idx >= 0 && idx < RECENTS_MAX) ? g_flags[idx] : 0;
}

static int filter_match(int filter, rec_cat_t c) {
    switch (filter) {
    case HR_F_ALL:    return c != REC_PHOTO;   /* photos stay out of the main history by default */
    case HR_F_GAMES:  return c == REC_GAME;
    case HR_F_MUSIC:  return c == REC_MUSIC;
    case HR_F_VIDEOS: return c == REC_VIDEO;
    case HR_F_BOOKS:  return c == REC_BOOK || c == REC_COMIC;
    default:          return c == REC_PHOTO;
    }
}

const recent_item_t *hr_session_item(void) {
    const music_status_t *ms = media_session_status();
    if (!ms || !ms->title[0] || media_session_video_active()) return NULL;
    /* a stopped video is never offered as something to continue (same rule as Home) */
    if (ms->kind && media_session_now_stopped()) return NULL;
    if (g_session_hidden[0] && strcmp(g_session_hidden, ms->title) == 0) return NULL;
    g_session_hidden[0] = '\0';   /* another song: the row is back */
    memset(&g_session, 0, sizeof(g_session));
    g_session.cat = ms->kind ? REC_VIDEO : REC_MUSIC;   /* a mixed queue parked on a video */
    snprintf(g_session.title, sizeof(g_session.title), "%.63s", ms->title);
    snprintf(g_session.sub, sizeof(g_session.sub), "%.79s", ms->artist[0] ? ms->artist : "Music queue");
    g_session.ts = time(NULL);
    g_session.prog = ms->dur_sec > 0 ? ms->pos_sec * 1000 / ms->dur_sec : RECENTS_PROG_NONE;
    return &g_session;
}

/* "continue" first (the music queue, then up to HR_CONT_MAX resumable items),
 * then "recent": the rest of the history, newest first, so nothing shows twice. */
int hr_rows(hr_row_t out[HR_MAX_ROWS]) {
    int n = 0, cnt = 0;
    const recent_item_t *it = recents_list(&cnt);
    int sess = (hr_filter == HR_F_ALL || hr_filter == HR_F_MUSIC) && hr_session_item() != NULL;
    unsigned char shown[RECENTS_MAX] = {0};
    hr_items = 0;
    for (int i = 0, k = 0; i < cnt; ++i) {
        if (!filter_match(hr_filter, it[i].cat)) continue;
        hr_items++;
        if (k < HR_CONT_MAX && (home_item_flags(i) & HR_RESUME) && !recents_done(&it[i])) { shown[i] = 1; k++; }
    }
    hr_items += sess;   /* the header counts the queue row too */
    if (sess || hr_items) {
        int any = sess;
        for (int i = 0; i < cnt; ++i) any |= shown[i];
        if (any) out[n++] = (hr_row_t){HR_ROW_HEAD, 0, 1};
        if (sess) out[n++] = (hr_row_t){HR_ROW_SESSION, -1, 1};
        for (int i = 0; i < cnt; ++i) if (shown[i]) out[n++] = (hr_row_t){HR_ROW_ITEM, i, 1};
    }
    int head = n;
    for (int i = 0; i < cnt && n < HR_MAX_ROWS; ++i)
        if (filter_match(hr_filter, it[i].cat) && !shown[i]) {
            if (n == head) out[n++] = (hr_row_t){HR_ROW_HEAD, 0, 0};
            out[n++] = (hr_row_t){HR_ROW_ITEM, i, 0};
        }
    return n;
}

void home_open_item(app_ctx_t *ctx, const recent_item_t *it) {
    if (!it) return;
    switch (it->cat) {
    case REC_GAME:
        if (it->path[0]) open_request_set(DOMAIN_GAMES, it->path, it->title);
        shell_push(ctx, DOMAIN_GAMES);
        return;
    case REC_MUSIC: case REC_VIDEO:
        if (it == &g_session) { if (!media_session_status()->playing) media_session_toggle_active(); }
        /* that file with its folder as the queue (as from Files): never a stale list */
        else if (it->path[0] && it->cat == REC_MUSIC) media_music_play_in_folder(it->path);
        else if (it->path[0]) media_video_play_in_folder(it->path);
        media_session_set_tab(it->cat == REC_VIDEO ? MEDIA_TAB_VIDEO : MEDIA_TAB_MUSIC);
        media_session_set_from_browse(0);
        media_session_set_browse(0);
        shell_push(ctx, DOMAIN_MEDIA);
        return;
    case REC_PHOTO:
        open_request_set(DOMAIN_PHOTOS, it->path, it->title);
        shell_push(ctx, DOMAIN_PHOTOS);
        return;
    default:   /* books, comics */
        open_request_set(DOMAIN_EBOOK, it->path, it->title);
        shell_push(ctx, DOMAIN_EBOOK);
        return;
    }
}

/* Newest item with a real resume point; else the newest entertainment item.
 * resumable (nullable) tells the two apart for the Home row label. */
/* The mini player already shows the loaded song / video: "continue" skips that
 * category so the two never show the same thing. */
static int skip_cat(rec_cat_t c) {
    if (c == REC_PHOTO) return 1;
    const char *t = media_session_now_title();
    if (!t || !t[0]) return 0;
    /* the current item (playing, paused or stopped) never shows here: skip its kind
     * (user decision: a stopped video is not offered as "continue" on Home) */
    int vid = media_session_video_active() || media_video_stopped();
    return vid ? (c == REC_VIDEO && media_session_has_video()) : (c == REC_MUSIC && media_session_has_track());
}

/* Songs and videos from outside the music / video library folders are never recorded
 * (core/recents.c recents_in_library, user decision 2026-12-13); kept here as a guard. */
static int from_library(const recent_item_t *it) { return recents_in_library(it->cat, it->path); }

const recent_item_t *home_continue_item(int *resumable) {
    int n = 0;
    const recent_item_t *it = recents_list(&n);
    if (resumable) *resumable = 1;
    for (int i = 0; i < n; ++i) if (!skip_cat(it[i].cat) && from_library(&it[i]) && (home_item_flags(i) & HR_RESUME) && !recents_done(&it[i])) return &it[i];
    if (resumable) *resumable = 0;
    for (int i = 0; i < n; ++i) if (!skip_cat(it[i].cat) && from_library(&it[i]) && !(home_item_flags(i) & HR_GONE) && !recents_done(&it[i])) return &it[i];
    return NULL;
}

int home_recent_active(void) { return hr_active; }

void home_recent_open(void) {
    hr_active = 1;
    hr_filter = HR_F_ALL;
    hr_sel = hr_scroll = 0;
    hr_sheet = hr_confirm = 0;
    home_recent_refresh();
}

const recent_item_t *hr_row_item(const hr_row_t *row) {
    int n = 0;
    const recent_item_t *it = recents_list(&n);
    if (row->type == HR_ROW_SESSION) return hr_session_item();
    return (row->type == HR_ROW_ITEM && row->idx >= 0 && row->idx < n) ? &it[row->idx] : NULL;
}

void hr_clamp(const hr_row_t *rows, int n) {
    if (n <= 0) { hr_sel = hr_scroll = 0; return; }
    if (hr_sel >= n) hr_sel = n - 1;
    if (hr_sel < 0) hr_sel = 0;
    while (hr_sel < n - 1 && rows[hr_sel].type == HR_ROW_HEAD) hr_sel++;
    if (hr_sel > 0 && rows[hr_sel].type == HR_ROW_HEAD) hr_sel--;
    if (hr_sel < hr_scroll) hr_scroll = (hr_sel > 0 && rows[hr_sel - 1].type == HR_ROW_HEAD) ? hr_sel - 1 : hr_sel;
    if (ui_dots()) { while (hr_scroll < hr_sel && hr_dots_row_y(rows, hr_sel + 1) > hr_dots_row_y(rows, n + 1)) hr_scroll++; return; }
    while (hr_scroll < hr_sel && hr_row_y(rows, n, hr_sel) + HR_ITEM_H > HR_LIST_BOTTOM) hr_scroll++;
}

int hr_row_y(const hr_row_t *rows, int n, int idx) {
    int y = HR_LIST_Y;
    for (int i = hr_scroll; i < idx && i < n; ++i) y += rows[i].type == HR_ROW_HEAD ? HR_HEAD_H : HR_ITEM_H + HR_GAP;
    return y;
}

static void step(const hr_row_t *rows, int n, int dir) {
    int s = hr_sel;
    for (int i = 0; i < n; ++i) {
        s = (s + dir + n) % n;
        if (rows[s].type != HR_ROW_HEAD) { hr_sel = s; return; }
    }
}

/* Sheet: 0 remove entry, 1 clear this filter, 2 show in files (when there is a file). */
int hr_sheet_count(const recent_item_t *it) { return (it && it->path[0] && !(it == hr_session_item())) ? 3 : 2; }

static void do_confirmed(app_ctx_t *ctx, const hr_row_t *row) {
    static const rec_cat_t cats[HR_FILTERS] = {0, REC_GAME, REC_MUSIC, REC_VIDEO, REC_BOOK, REC_PHOTO};
    const music_status_t *ms = media_session_status();
    if (hr_sheet_sel == 0 && row->type == HR_ROW_ITEM) { recents_remove(row->idx); shell_toast(ctx, "Removed from recent activity", 0); }
    else if (hr_sheet_sel == 0) {   /* the queue row */
        if (ms) snprintf(g_session_hidden, sizeof(g_session_hidden), "%s", ms->title);
        shell_toast(ctx, "Removed from recent activity. The music queue is untouched", 0);
    }
    else if (hr_sheet_sel == 1) {
        if ((hr_filter == HR_F_ALL || hr_filter == HR_F_MUSIC) && ms) snprintf(g_session_hidden, sizeof(g_session_hidden), "%s", ms->title);
        if (hr_filter == HR_F_BOOKS) recents_clear(REC_COMIC);
        recents_clear(cats[hr_filter]);
        shell_toast(ctx, "History cleared. Your files and saves are untouched", 0);
    }
    hr_sheet = hr_confirm = 0;
    home_recent_refresh();
}

void home_recent_on_action(app_ctx_t *ctx, input_action_t act) {
    static hr_row_t rows[HR_MAX_ROWS];
    int n = hr_rows(rows);
    hr_clamp(rows, n);
    const hr_row_t *cur = n > 0 ? &rows[hr_sel] : NULL;
    const recent_item_t *it = cur ? hr_row_item(cur) : NULL;
    if (hr_confirm) {   /* cancel (0) is the default */
        if (act == ACT_BACK) hr_confirm = 0;
        else if (act == ACT_LEFT || act == ACT_RIGHT) hr_confirm = act == ACT_RIGHT ? 2 : 1;
        else if (act == ACT_CONFIRM) { if (hr_confirm == 2 && cur) do_confirmed(ctx, cur); else hr_confirm = 0; }
        return;
    }
    if (hr_sheet) {
        int sn = hr_sheet_count(it);
        if (act == ACT_BACK || act == ACT_SEC) hr_sheet = 0;
        else if (act == ACT_UP) hr_sheet_sel = (hr_sheet_sel + sn - 1) % sn;
        else if (act == ACT_DOWN) hr_sheet_sel = (hr_sheet_sel + 1) % sn;
        else if (act == ACT_CONFIRM) {
            if (hr_sheet_sel == 2 && it) { hr_sheet = 0; open_request_set(DOMAIN_FILES, it->path, NULL); shell_push(ctx, DOMAIN_FILES); }
            else if (hr_sheet_sel == 0 && cur) do_confirmed(ctx, cur);   /* one entry: no dialog, the toast says it */
            else hr_confirm = 1;
        }
        return;
    }
    if (act == ACT_BACK) { hr_active = 0; return; }
    if (act == ACT_L1 || act == ACT_R1) {
        hr_filter = (hr_filter + (act == ACT_R1 ? 1 : HR_FILTERS - 1)) % HR_FILTERS;
        hr_sel = hr_scroll = 0;
        return;
    }
    if (act == ACT_SEC && cur) { hr_sheet = 1; hr_sheet_sel = 0; return; }   /* Y: options */
    if (n == 0) return;
    if (act == ACT_UP) step(rows, n, -1);
    else if (act == ACT_DOWN) step(rows, n, +1);
    else if (act == ACT_L2 || act == ACT_LEFT) hr_sel -= 5;
    else if (act == ACT_R2 || act == ACT_RIGHT) hr_sel += 5;
    else if (act == ACT_CONFIRM && it) {
        if (cur->type == HR_ROW_ITEM && (home_item_flags(cur->idx) & HR_GONE)) {
            shell_toast(ctx, "That file isn't on the card any more. The entry stays until you remove it", 1);
            return;
        }
        home_open_item(ctx, it);
        return;
    }
    hr_clamp(rows, n);
}
