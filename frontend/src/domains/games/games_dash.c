/* SPDX-License-Identifier: AGPL-3.0-only */
/* Play Time: its four lists, the cursor and the buttons (games_dash.h). */
#define _DEFAULT_SOURCE   /* strdup */
#include "domains/games/games_dash_priv.h"
#include "core/ui.h"
#include "domains/games/achv_list.h"
#include "domains/games/games_about.h"
#include "domains/games/games_fav.h"
#include "domains/games/games_marks.h"
#include "domains/games/games_time.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static dash_t   D;
static int      g_stale = 1;
static unsigned g_trev, g_mrev;

static void free_list(void) {
    for (int i = 0; D.v && i < D.n; ++i) { free((char *)D.v[i].folder); free((char *)D.v[i].rel); }
    free(D.v);
    D.v = NULL;
    D.n = 0;
}

static void note_revs(void) { g_trev = games_time_rev(); g_mrev = games_marks_rev(); }

static void sums(void) {
    games_stats_sums(&D.sums);
    games_stats_days(NULL, NULL, STATS_WEEK, D.day);
    if (ui_dots()) games_stats_days(NULL, NULL, DASH_YEAR, D.year);
}

/* The cursor follows its game to its new place, or stays on its row. */
static void load(void) {
    if (D.list == DASH_ACHV) {
        unsigned id = games_dash_achv_id(D.sel);
        free_list();
        D.n = games_dash_achv_load();
        int at = games_dash_achv_at(id);
        if (at >= 0) D.sel = at;
        if (D.sel >= D.n) D.sel = D.n > 0 ? D.n - 1 : 0;
        sums();
        note_revs();
        g_stale = 0;
        return;
    }
    char *folder = D.v && D.n ? strdup(D.v[D.sel].folder) : NULL, *rel = D.v && D.n ? strdup(D.v[D.sel].rel) : NULL;
    free_list();
    game_stat_t *v = NULL;
    int n = games_stats_list((stats_sort_t)D.list, &v), k = 0;
    for (int i = 0; i < n; ++i) {   /* its strings go when a number changes: keep our own */
        char *a = strdup(v[i].folder), *b = strdup(v[i].rel);
        if (!a || !b) { free(a); free(b); continue; }
        v[k] = v[i];
        v[k].folder = a; v[k].rel = b;
        if (folder && rel && !strcmp(a, folder) && !strcmp(b, rel)) D.sel = k;
        ++k;
    }
    free(folder);
    free(rel);
    D.v = v;
    D.n = k;
    if (D.sel >= k) D.sel = k > 0 ? k - 1 : 0;
    sums();
    note_revs();
    g_stale = 0;
}

const dash_t *games_dash_state(void) {
    if (g_stale || g_trev != games_time_rev() || g_mrev != games_marks_rev()) load();
    return &D;
}

void games_dash_reset(void) { free_list(); games_dash_achv_free(); D.list = D.sel = 0; g_stale = 1; }
void games_dash_stale(void) { games_marks_poll(); g_stale = 1; }

int games_dash_any(void) {
    const dash_t *d = games_dash_state();
    return d->sums.games > 0 || d->sums.finished > 0;
}

const char *games_span_label(const game_sums_t *s) {
    static char b[24];
    if (!s->clock || s->span < 1) return NULL;
    if (s->span == 1) return "Today";
    snprintf(b, sizeof(b), "Last %d days", s->span);
    return b;
}

int games_stat_con(const game_stat_t *g) { return g->rom ? g->rom->con : games_sys_find(g->folder); }

/* ---- buttons ---- */

static void go_list(int list) {
    free_list();   /* first row: nothing to follow */
    games_dash_achv_free();
    D.list = list;
    D.sel = 0;
    g_stale = 1;
}

int games_done_toggle(app_ctx_t *ctx, const char *folder, const char *rel) {
    int on = !games_done_of(folder, rel);
    char m[64], t[32] = "";
    game_time_t k;
    if (games_time_get(folder, rel, &k)) games_time_text(k.secs, t, sizeof(t));
    if (games_done_set(folder, rel, on) != 0) { shell_toast(ctx, "Couldn't save that", 1); return -1; }
    snprintf(m, sizeof(m), "Finished!%s%s", t[0] ? " " : "", t);
    shell_toast(ctx, on ? m : "Marked as not finished", 0);
    return 0;
}

void games_dash_picked(app_ctx_t *ctx, int what) {
    if (what == DS_NONE || D.n <= 0 || !D.v) return;
    game_stat_t *g = &D.v[D.sel];
    if (what == DS_DONE) {
        if (games_done_toggle(ctx, g->folder, g->rel) != 0 || D.list != STATS_DONE) return;
        /* on the finished list it keeps its row until the list is left: one more press brings it back */
        const game_done_t *d = games_done_of(g->folder, g->rel);
        g->done = d != NULL;
        if (d) g->done_when = d->when;
        sums();
        note_revs();
    } else if (what == DS_FAV && g->rom) {
        int n = 0, on = !g->rom->favorite;
        const game_rom_t *all = games_lib_roms(g->rom->con, &n);
        if (games_fav_set(g->rom->con, (int)(g->rom - all), on) != 0) shell_toast(ctx, "Couldn't save favorites", 1);
        else shell_toast(ctx, on ? "Added to favorites" : "Removed from favorites", 0);
    } else if (what == DS_CLOCK) shell_open_clock(ctx);
    else if (what == DS_FORGET) {
        if (games_stats_forget(g->folder, g->rel) != 0) shell_toast(ctx, "Couldn't save that", 1);
        else shell_toast(ctx, "Forgotten", 0);
        g_stale = 1;
    }
}

int games_dash_action(app_ctx_t *ctx, input_action_t act) {
    if (games_dash_modal()) { games_dash_picked(ctx, games_dash_sheet_action(act)); return DASH_STAY; }
    if (games_dash_achv_shown()) { achv_list_action(act); return DASH_STAY; }
    const dash_t *d = games_dash_state();
    int page = games_dash_page(), con = ui_console(), s = D.sel;
    if (act == ACT_BACK) {
        if (D.list == STATS_DONE) g_stale = 1;   /* what was unmarked goes now */
        return con ? DASH_BACK : DASH_RAIL;
    }
    if (act == ACT_LEFT && !con) return DASH_RAIL;
    if (!games_dash_any()) return DASH_STAY;
    if (act == ACT_L1 || act == ACT_R1) { go_list((D.list + (act == ACT_R1 ? 1 : DASH_LISTS - 1)) % DASH_LISTS); return DASH_STAY; }
    if (d->n <= 0) return DASH_STAY;
    if (act == ACT_UP) --s;
    else if (act == ACT_DOWN) ++s;
    else if (act == ACT_LEFT) s -= page;
    else if (act == ACT_RIGHT) s += page;
    D.sel = s < 0 ? 0 : s >= D.n ? D.n - 1 : s;
    if (D.list == DASH_ACHV) { if (act == ACT_CONFIRM) games_dash_achv_open(D.sel); }
    else if (act == ACT_CONFIRM) games_about_open_stat(&D.v[D.sel]);
    else if (act == ACT_SEC) games_dash_sheet_open(&D.v[D.sel]);
    return DASH_STAY;
}

const char *games_dash_hint(void) {
    if (games_dash_modal()) return games_dash_sheet_hint();
    if (games_dash_achv_shown()) return achv_list_hint();
    int con = ui_console();
    if (!games_dash_any()) return "[B] Back";
    if (games_dash_state()->n <= 0) return con ? "[B] Back" : "[L1 R1] List  [B] Back";
    if (D.list == DASH_ACHV) return con ? "[A] All of this game  [B] Back" : "[A] All of this game  [L1 R1] List  [B] Back";
    return con ? "[A] Details  [Y] Options  [B] Back" : "[A] Details  [Y] Options  [L1 R1] List  [B] Back";
}

const char *games_dash_meta(void) {
    static char m[32];
    const dash_t *d = games_dash_state();
    if (d->n <= 0 || games_dash_achv_shown()) return NULL;
    snprintf(m, sizeof(m), ui_dots() ? "%d of %d" : "%d / %d", d->sel + 1, d->n);
    return m;
}
