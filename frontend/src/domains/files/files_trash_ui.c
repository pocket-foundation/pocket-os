/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Files trash place (files-audit R-04, fs_lvl LVL_TRASH). Listed under the
 * cards in Files' drive list while a card's trash holds something. Rows: the
 * name, its folder and the day it was deleted. A: put back (focused) or
 * delete forever; Y: put back all or empty trash. Deleting forever asks
 * first (cancel focused) and runs as a delete job on the transfer worker.
 * Storage and the 30-day rule: core/trash.h, shared with Photos. */
#include "domains/files/files_dots.h"
#include "core/trash.h"
#include "domains/files/files_xfer.h"
#include "core/empty_state.h"
#include "core/kb.h"
#include "core/sprite.h"
#include "core/ui.h"
#include "core/kb_form.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { TS_NONE = 0, TS_ITEM, TS_ALL, TS_ASK };
static int g_cnt[2];                 /* items per card, read on entering the drive list */
static int g_card, g_n, g_sel, g_sheet, g_ksel, g_ask_all;
static char g_root[MAX_P];
static trash_item_t *g_it;

static const char *card_root(int c) {
    static char sd1[MAX_P];
    if (c == 0) { fs_sd1_root(sd1, sizeof(sd1)); return sd1; }
    return fs_sd2_root();
}

void fs_trash_refresh(void) {
    if (!xf_active()) trash_check();   /* not while a delete job works on the same list */
    g_cnt[0] = trash_count(card_root(0));
    g_cnt[1] = fs_sd2_present() ? trash_count(card_root(1)) : 0;
}
int fs_trash_rows(void) { return (g_cnt[0] > 0) + (g_cnt[1] > 0); }
int fs_trash_row_card(int i) { return (i == 0 && g_cnt[0] > 0) ? 0 : 1; }
void fs_trash_row_text(int i, char *out, size_t cap) {
    int c = fs_trash_row_card(i);
    snprintf(out, cap, "%s \xC2\xB7 %d item%s", c ? "SD2" : "SD1", g_cnt[c], g_cnt[c] == 1 ? "" : "s");
}

/* g_it stays in index order (oldest first); the list shows it newest first:
 * display row d is item g_n - 1 - d. */
static int item_of(int d) { return g_n - 1 - d; }
static void save(void) { trash_save(g_root, g_it, g_n); g_cnt[g_card] = g_n; if (g_sel >= g_n) g_sel = g_n > 0 ? g_n - 1 : 0; }

/* Items on their way out leave the list at once but the index only when they are
 * really gone: a cancelled or failed delete brings the rest back. */
static int g_dropped;
static void settle(void) {
    if (!g_dropped || xf_active()) return;
    g_dropped = 0;
    free(g_it); g_it = NULL;
    g_n = trash_load(g_root, &g_it);   /* skips what no longer exists */
    save();
}

/* Item `which` (all when < 0) to the delete worker. Returns how many, -1 not started. */
static int drop(app_ctx_t *ctx, int which) {
    if (xf_active()) { shell_toast(ctx, "Wait for the transfer to finish", 1); return -1; }
    char (*ids)[FS_NAME] = malloc((size_t)(g_n > 0 ? g_n : 1) * sizeof(*ids));
    trash_item_t *rest = malloc((size_t)(g_n > 0 ? g_n : 1) * sizeof(*rest));
    if (!ids || !rest) { free(ids); free(rest); return -1; }
    int k = 0, w = 0;
    for (int i = 0; i < g_n; ++i) {
        int go = which >= 0 ? i == which : 1;
        if (go) str_copy(ids[k++], FS_NAME, g_it[i].id); else rest[w++] = g_it[i];
    }
    char tdir[MAX_P]; trash_dir(g_root, tdir, sizeof(tdir));
    int rc = k > 0 ? fs_xfer_begin(ctx, XF_DELETE, tdir, (const char (*)[FS_NAME])ids, k, NULL) : 0;
    free(ids);
    if (rc != 0) { free(rest); return -1; }
    memcpy(g_it, rest, (size_t)w * sizeof(*rest));
    free(rest);
    g_n = w;
    if (g_sel >= g_n) g_sel = g_n > 0 ? g_n - 1 : 0;
    g_cnt[g_card] = g_n;
    if (k > 0) g_dropped = 1;
    return k;
}

void fs_trash_enter(app_ctx_t *ctx, int card) {
    (void)ctx;
    free(g_it); g_it = NULL;
    g_card = card; g_sel = 0; g_sheet = TS_NONE;
    str_copy(g_root, sizeof(g_root), card_root(card));
    g_n = trash_load(g_root, &g_it);
    g_dropped = xf_active();   /* a delete may still be running: look again after it */
    fs_lvl = LVL_TRASH;
}

static void leave(void) { free(g_it); g_it = NULL; g_n = 0; g_sheet = TS_NONE; fs_lvl = LVL_ROOTS; fs_trash_refresh(); }

static int restore_one(int i, char *as, size_t cap) {
    if (trash_restore(g_root, &g_it[i], as, cap) != 0) return -1;
    memmove(&g_it[i], &g_it[i + 1], (size_t)(g_n - i - 1) * sizeof(*g_it));
    g_n--;
    return 0;
}

static void put_back(app_ctx_t *ctx, int all) {
    char m[MAX_P + 64], as[FS_NAME];
    if (xf_active()) { shell_toast(ctx, "Wait for the transfer to finish", 1); return; }
    if (!all) {
        int i = item_of(g_sel);
        char where[MAX_P], name[FS_NAME];
        fs_card_path(where, sizeof(where), g_it[i].orig);
        str_copy(name, sizeof(name), g_it[i].name);
        if (restore_one(i, as, sizeof(as)) != 0) { shell_toast(ctx, "Couldn't put it back", 1); return; }
        if (strcmp(as, name)) snprintf(m, sizeof(m), "Put back as %s", as);
        else snprintf(m, sizeof(m), "Put back in %s", where);
        save();
        shell_toast(ctx, m, 0);
        return;
    }
    int n0 = g_n, bad = 0;
    for (int i = g_n - 1; i >= 0; --i) bad += restore_one(i, as, sizeof(as)) != 0;
    save(); g_sel = 0;
    if (bad) snprintf(m, sizeof(m), "%d item%s couldn't be put back", bad, bad == 1 ? "" : "s");
    else snprintf(m, sizeof(m), "Put back %d item%s", n0, n0 == 1 ? "" : "s");
    shell_toast(ctx, m, bad > 0);
}

void fs_trash_action(app_ctx_t *ctx, input_action_t act) {
    if (g_sheet == TS_NONE) settle();   /* never under an open sheet: its item must not move */
    if (g_sheet == TS_ASK) {   /* delete forever / empty trash: cancel focused */
        if (act == ACT_BACK || (act == ACT_CONFIRM && g_ksel == 0)) { g_sheet = g_ask_all ? TS_ALL : TS_ITEM; g_ksel = 1; return; }
        if (act == ACT_LEFT) g_ksel = 0;
        else if (act == ACT_RIGHT) g_ksel = 1;
        else if (act == ACT_CONFIRM) { g_sheet = TS_NONE; if (g_n > 0) drop(ctx, g_ask_all ? -1 : item_of(g_sel)); }
        return;
    }
    if (g_sheet != TS_NONE) {   /* item: put back / delete forever; Y: put back all / empty trash */
        if (act == ACT_BACK || (act == ACT_SEC && g_sheet == TS_ALL)) { g_sheet = TS_NONE; return; }
        if (act == ACT_LEFT || act == ACT_RIGHT) { g_ksel ^= 1; return; }
        if (act != ACT_CONFIRM) return;
        int all = g_sheet == TS_ALL;
        if (g_ksel == 1) { g_ask_all = all; g_sheet = TS_ASK; g_ksel = 0; return; }
        g_sheet = TS_NONE;
        if (g_n > 0) put_back(ctx, all);
        return;
    }
    int page = ui_dots() ? ui_rows_fit(614, FD_ROW2, 4) : 6;
    switch (act) {
    case ACT_BACK: leave(); break;
    case ACT_UP: if (g_n > 0) g_sel = (g_sel + g_n - 1) % g_n; break;
    case ACT_DOWN: if (g_n > 0) g_sel = (g_sel + 1) % g_n; break;
    case ACT_L2: case ACT_LEFT: g_sel -= page; if (g_sel < 0) g_sel = 0; break;
    case ACT_R2: case ACT_RIGHT: if (g_n > 0) { g_sel += page; if (g_sel >= g_n) g_sel = g_n - 1; } break;
    case ACT_CONFIRM: if (g_n > 0) { g_sheet = TS_ITEM; g_ksel = 0; } break;
    case ACT_SEC: if (g_n > 0) { g_sheet = TS_ALL; g_ksel = 0; } break;
    default: break;
    }
}

int fs_trash_sheet(void) { return g_sheet; }
int fs_trash_asks(void) { return g_sheet == TS_ASK; }
int fs_trash_ksel(void) { return g_ksel; }
int fs_trash_ask_all(void) { return g_ask_all; }
int fs_trash_n(void) { return g_n; }
int fs_trash_sel(void) { return g_sel; }
int fs_trash_card_open(void) { return g_card; }
const trash_item_t *fs_trash_item(int d) { return (d >= 0 && d < g_n) ? &g_it[item_of(d)] : NULL; }   /* display row d */

const char *fs_trash_hint(void) {
    if (g_sheet == TS_ASK) return "[Left/Right] Choose   [A] OK   [B] Cancel";
    if (g_sheet != TS_NONE) return "[Left/Right] Choose   [A] OK   [B] Close";
    return g_n > 0 ? "[A] Choose   [Y] Options   [B] Back" : "[B] Back";
}
const char *fs_trash_meta(void) {
    static char m[32];
    if (g_sheet != TS_NONE || g_n <= 0) return NULL;
    snprintf(m, sizeof(m), "%d / %d", g_sel + 1, g_n);
    return m;
}

/* ---- drawing ---- */

void fs_trash_when(time_t t, char *out, size_t cap) {
    time_t now = time(NULL);
    struct tm a, b;
    if (!localtime_r(&t, &a) || !localtime_r(&now, &b)) { snprintf(out, cap, "Deleted"); return; }
    if (trash_days_left(t) < 0) { snprintf(out, cap, "Deleted"); return; }   /* no right date */
    long da = (long)a.tm_year * 400 + a.tm_yday, db = (long)b.tm_year * 400 + b.tm_yday, d = db - da;
    static const char *const mon[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    if (a.tm_year != b.tm_year) d = (long)((now - t) / 86400);
    if (d <= 0) snprintf(out, cap, "Deleted today");
    else if (d == 1) snprintf(out, cap, "Deleted yesterday");
    else if (d < 7) snprintf(out, cap, "Deleted %ld days ago", d);
    else snprintf(out, cap, "Deleted %d %s", a.tm_mday % 100, mon[a.tm_mon % 12]);
}

/* The title and the text of the sheet that is open; returns through *all whether it is about everything. */
void fs_trash_words(char *t, size_t tn, char *sub, size_t sn, int *whole) {
    int ask = g_sheet == TS_ASK, all = ask ? g_ask_all : g_sheet == TS_ALL;
    const trash_item_t *it = fs_trash_item(g_sel);
    char where[MAX_P];
    *whole = all;
    if (ask && all) snprintf(t, tn, "Empty trash?");
    else if (ask) snprintf(t, tn, "Delete %s for good?", it ? it->name : "this");
    else if (all) snprintf(t, tn, "Trash \xC2\xB7 %d item%s", g_n, g_n == 1 ? "" : "s");
    else snprintf(t, tn, "%s", it ? it->name : "");
    if (ask) snprintf(sub, sn, "%s", all ? "Everything in the trash is deleted. This can't be undone." : "This can't be undone.");
    else if (all) snprintf(sub, sn, "Put everything back where it was, or delete it all.");
    else { fs_card_path(where, sizeof(where), it ? it->orig : ""); snprintf(sub, sn, "From %s", where); }
}

/* Two keys (or the cancel / delete question) in a panel over the list. */
static void sheet(app_ctx_t *ctx, SDL_Renderer *r) {
    int ask = g_sheet == TS_ASK, all;
    char t[FS_NAME + 48], sub[MAX_P + 32];
    fs_trash_words(t, sizeof(t), sub, sizeof(sub), &all);
    const kb_btn_t question[2] = {{"Cancel", KEY_ESC, 0}, {all ? "Empty trash" : "Delete", KEY_DNG, KB_BTN_ICON(ICON_TRASH)}};
    const kb_btn_t choice[2] = {{all ? "Put back all" : "Put back", KEY_ALPHA, 0},
                                {all ? "Empty trash" : "Delete forever", KEY_DNG, KB_BTN_ICON(ICON_TRASH)}};
    fs_ask_sheet(ctx, r, t, sub, ask ? question : choice, g_ksel);
}

void fs_trash_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int c = m->console, mx = 32, rw = SCREEN_W - 64;
    int over = g_sheet != TS_NONE || fs_sheet != SHEET_NONE || fs_xfer_modal();
    if (over) kb_focus_suppress(1);
    /* crumb: trash chip + the card, count on the right */
    int cy = c ? TOPBAR_H + 8 + 24 : 106, cp = c ? m->secondary_px : 20, mp = ui_meta_px();
    int cw = font_measure(f, "Trash", cp, FONT_SEMIBOLD) + (c ? 76 : 58);
    draw_rrect(r, mx, cy - (c ? 24 : 22), cw, c ? 48 : 44, c ? 16 : KB_R_KEY, th->track);
    sprite_icon(r, ICON_TRASH, c ? 28 : 24, mx + (c ? 32 : 26), cy, th->text);
    font_draw(f, r, "Trash", mx + (c ? 56 : 46), kb_ty(cy, cp), cp, FONT_SEMIBOLD, th->text);
    font_draw(f, r, g_card ? "SD2" : "SD1", mx + cw + 16, kb_ty(cy, cp), cp, FONT_MEDIUM, th->muted);
    char meta[64];
    snprintf(meta, sizeof(meta), "%d item%s \xC2\xB7 kept %d days", g_n, g_n == 1 ? "" : "s", TRASH_DAYS);
    font_draw_tnum_right(f, r, meta, SCREEN_W - mx, kb_ty(cy, mp), mp, FONT_MEDIUM, th->muted);
    int y0 = c ? TOPBAR_H + 8 + 48 + 10 : 142;
    if (g_n == 0) {
        empty_state_t es = {PH_FOLDER, "Trash is empty", "Deleted files wait here until you empty it.", NULL, "[B] Back"};
        empty_state_render(r, f, th, mx, y0, rw, KB_CONTENT_H - y0 - 8, &es);
    } else {
        int rh = c ? m->row_h : 72, gap = c ? m->row_gap : 0, pp = c ? m->primary_px : 21, sp = c ? m->secondary_px : 16;
        int vis = (KB_CONTENT_H - 6 - y0 + gap) / (rh + gap);
        static int first;
        if (vis < 1) vis = 1;
        ui_scroll_follow(&first, g_sel, vis, g_n);
        int tile = c ? m->icon_tile : 0, tx = c ? mx + m->row_pad + tile + 20 : mx + 76;
        for (int d = first; d < g_n && d < first + vis; ++d) {
            int y = y0 + (d - first) * (rh + gap), foc = d == g_sel;
            const trash_item_t *it = fs_trash_item(d);
            kb_list_row(r, th, mx, y, rw, rh, foc);
            SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
            int ic = fs_kind_icon(fs_classify(it->name, it->is_dir));
            if (c) fs_tile(r, th, mx + m->row_pad, y + rh / 2, ic, foc, fg);
            else sprite_icon(r, ic, 24, mx + 34, y + rh / 2, fg);
            char where[MAX_P], when[40], sub[MAX_P + 64];
            fs_card_path(where, sizeof(where), it->orig);
            fs_trash_when(it->when, when, sizeof(when));
            snprintf(sub, sizeof(sub), "%s \xC2\xB7 from %s", when, where);
            int l1 = y + rh * 36 / 100, l2 = y + rh * 70 / 100;
            font_draw_ellipsis(f, r, it->name, tx, kb_ty(l1, pp), mx + rw - 24 - tx, pp, FONT_SEMIBOLD, fg);
            font_draw_ellipsis(f, r, sub, tx, kb_ty(l2, sp), mx + rw - 24 - tx, sp, FONT_MEDIUM, mu);
        }
    }
    if (!over) return;
    kb_focus_suppress(0);
    if (fs_xfer_modal() || fs_sheet == SHEET_XFER || fs_sheet == SHEET_RESULT) fs_xfer_render(ctx, r);
    else if (g_sheet != TS_NONE) sheet(ctx, r);
}
