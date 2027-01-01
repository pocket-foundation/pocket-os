/* SPDX-License-Identifier: AGPL-3.0-only */
/* Universal search (REQ §13.1-13.2, docs/ux/02 §5): the shared keyboard
 * (core/osk.h) types the query; 250 ms after typing stops the on-demand index
 * is searched and the results behind the keyboard and its feedback line
 * update. Results are grouped by source: A opens the hit in its app, Y its
 * options (open / show in files), X edits the query, L1/R1 pick a source.
 * Every entry (Home, START, the switcher) starts empty with the keyboard up;
 * coming back from an opened hit (shell_back: on_return) keeps the results. */
#include "domains/search/search_screen.h"
#include "domains/search/search_job.h"
#include "domains/search/search_priv.h"
#include "core/dev_mode.h"
#include "core/osk.h"
#include "core/recents.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

int  ss_osk_open = 0;
char ss_query[MAX_QUERY_LEN + 1] = "";
char ss_recent_q[RECENT_Q_MAX][MAX_QUERY_LEN + 1];
int  ss_tab = 0, ss_sel = 0, ss_scroll = 0;
si_top_t ss_top[SK_COUNT];
char ss_shown[MAX_QUERY_LEN + 1] = "";

static Uint32   g_changed_at;
static int      g_dirty;
static unsigned g_seen_gen, g_seen_clear;

static const char *const k_label[SK_COUNT] = {"Games", "Music", "Videos", "Books", "Photos", "Files", "Settings"};

int ss_total(void) {
    int t = 0;
    for (int k = 0; k < SK_COUNT; ++k) t += ss_top[k].total;
    return t;
}

int ss_recent_count(void) {
    int n = 0;
    while (n < RECENT_Q_MAX && ss_recent_q[n][0]) n++;
    return n;
}

/* Feedback line under the keyboard's field: count and best match. */
static void osk_feedback(void) {
    if (!ss_osk_open) return;
    char m[96] = "";
    if (!ss_query[0]) m[0] = '\0';
    else if (!ss_shown[0] || g_dirty) snprintf(m, sizeof(m), "\xE2\x80\xA6");
    else {
        const si_hit_t *best = NULL;
        for (int k = 0; k < SK_COUNT; ++k)
            if (ss_top[k].n && (!best || ss_top[k].hits[0].score > best->score)) best = &ss_top[k].hits[0];
        int t = ss_total();
        if (!best) snprintf(m, sizeof(m), sj_indexing() ? "Indexing your library\xE2\x80\xA6" : "No matches");
        else snprintf(m, sizeof(m), "%d %s \xC2\xB7 %.40s (%s)", t, t == 1 ? "match" : "matches", best->name, k_label[best->kind]);
    }
    osk_set_msg(m, 0);
}

static void run_query(void) {
    sj_query(ss_query, ss_top);
    snprintf(ss_shown, sizeof(ss_shown), "%s", ss_query);
    g_dirty = 0;
    g_seen_gen = sj_gen();
    ss_sel = ss_scroll = 0;
    osk_feedback();
}

void ss_tick(void) {
    if (ss_osk_open && strcmp(osk_text(), ss_query) != 0) {   /* typed or deleted */
        snprintf(ss_query, sizeof(ss_query), "%s", osk_text());
        g_changed_at = SDL_GetTicks();
        g_dirty = 1;
        osk_feedback();
    }
    if (g_dirty && (dev_snapshot_active() || SDL_GetTicks() - g_changed_at >= SS_DEBOUNCE_MS)) run_query();
    else if (!g_dirty && ss_shown[0] && sj_gen() != g_seen_gen) run_query();   /* a source finished indexing */
}

int ss_rows(ss_row_t out[SS_MAX_ROWS]) {
    int n = 0;
    for (int k = 0; k < SK_COUNT; ++k) {
        const si_top_t *t = &ss_top[k];
        if ((ss_tab != 0 && ss_tab_kind(ss_tab) != k) || t->n == 0) continue;
        int show = ss_tab == 0 ? (t->n < SS_ALL_PER ? t->n : SS_ALL_PER) : t->n;
        if (ss_tab == 0 && !ui_dots()) out[n++] = (ss_row_t){ROW_HEAD, k, 0};
        for (int i = 0; i < show; ++i) out[n++] = (ss_row_t){ROW_HIT, k, i};
        if (ss_tab == 0 && t->total > show) out[n++] = (ss_row_t){ROW_MORE, k, 0};
    }
    return n;
}

void ss_clamp(const ss_row_t *rows, int n) {
    if (n <= 0) { ss_sel = ss_scroll = 0; return; }
    if (ss_sel >= n) ss_sel = n - 1;
    if (ss_sel < 0) ss_sel = 0;
    while (ss_sel < n - 1 && rows[ss_sel].type == ROW_HEAD) ss_sel++;
    if (ss_sel < ss_scroll) ss_scroll = ss_sel > 0 && rows[ss_sel - 1].type == ROW_HEAD ? ss_sel - 1 : ss_sel;
    if (ss_sel >= ss_scroll + ss_page_rows()) ss_scroll = ss_sel - ss_page_rows() + 1;
    if (ss_scroll < 0) ss_scroll = 0;
}

static void push_recent_query(const char *q) {
    if (!q || !q[0] || recents_paused()) return;   /* incognito: no search history either */
    int found = -1;
    for (int i = 0; i < RECENT_Q_MAX; ++i) if (strcmp(ss_recent_q[i], q) == 0) { found = i; break; }
    int limit = (found >= 0) ? found : RECENT_Q_MAX - 1;
    for (int i = limit; i > 0; --i) snprintf(ss_recent_q[i], sizeof(ss_recent_q[i]), "%s", ss_recent_q[i - 1]);
    snprintf(ss_recent_q[0], sizeof(ss_recent_q[0]), "%s", q);
}

static void open_keyboard(void) {
    osk_cfg_t c = {"Search", "Games, music, videos, books, photos, files, settings", "Search", 0, MAX_QUERY_LEN, 1, 0,
                   "Type a few letters first"};
    osk_open_cfg(&c, ss_query, NULL, 0);
    ss_osk_open = 1;
    osk_feedback();
}

static void close_keyboard(void) {
    ss_osk_open = 0;
    osk_reset();
}

static void set_query(const char *q) {
    snprintf(ss_query, sizeof(ss_query), "%s", q);
    run_query();
    ss_tab = 0;
}

static void on_enter(app_ctx_t *ctx, domain_id_t from) {
    (void)ctx; (void)from;
    sj_prepare();
    if (recents_clear_gen() != g_seen_clear) {   /* settings > lock & privacy > clear history */
        g_seen_clear = recents_clear_gen();
        memset(ss_recent_q, 0, sizeof(ss_recent_q));
    }
    ss_query[0] = ss_shown[0] = '\0';   /* user decision D21: a fresh search every time */
    memset(ss_top, 0, sizeof(ss_top));
    g_dirty = 0;
    ss_tab = ss_sel = ss_scroll = 0;
    ss_opts_open = 0;
    open_keyboard();
}

static void osk_on_action(app_ctx_t *ctx, input_action_t act) {
    osk_event_t ev = osk_action(act);
    if (ev == OSK_NONE) return;
    ss_tick();   /* pick up the last key before closing */
    close_keyboard();
    if (ev == OSK_SUBMIT) {
        if (g_dirty || strcmp(ss_shown, ss_query) != 0) run_query();
        push_recent_query(ss_query);
        ss_tab = 0;
        ss_sel = ss_scroll = 0;
    } else if (!ss_query[0] && ss_recent_count() == 0) shell_back(ctx);   /* nothing to show: leave */
}

static void step_sel(const ss_row_t *rows, int n, int dir) {
    int s = ss_sel;
    for (int i = 0; i < n; ++i) {
        s = (s + dir + n) % n;
        if (rows[s].type != ROW_HEAD) { ss_sel = s; return; }
    }
}

static void landing_action(app_ctx_t *ctx, input_action_t act) {
    int rc = ss_recent_count();
    if (act == ACT_BACK) { shell_back(ctx); return; }
    if (act == ACT_CTX || act == ACT_SEC || (act == ACT_CONFIRM && rc == 0)) { open_keyboard(); return; }
    if (rc == 0) return;
    if (act == ACT_UP) ss_sel = (ss_sel + rc - 1) % rc;
    else if (act == ACT_DOWN) ss_sel = (ss_sel + 1) % rc;
    else if (act == ACT_CONFIRM && ss_sel < rc) { set_query(ss_recent_q[ss_sel]); push_recent_query(ss_query); }
}

static void results_action(app_ctx_t *ctx, input_action_t act) {
    static ss_row_t rows[SS_MAX_ROWS];
    int n = ss_rows(rows);
    if (act == ACT_BACK) { shell_back(ctx); return; }
    if (act == ACT_CTX) { open_keyboard(); return; }   /* edit the query */
    if (act == ACT_L1 || act == ACT_R1) {
        ss_tab = (ss_tab + (act == ACT_R1 ? 1 : SS_TABS - 1)) % SS_TABS;
        ss_sel = ss_scroll = 0;
        return;
    }
    if (n == 0) { if (act == ACT_CONFIRM) open_keyboard(); return; }
    ss_clamp(rows, n);
    const ss_row_t *cur = &rows[ss_sel];
    if (act == ACT_UP)        step_sel(rows, n, -1);
    else if (act == ACT_DOWN) step_sel(rows, n, +1);
    else if (act == ACT_LEFT || act == ACT_L2)  ss_sel -= ss_page_rows();
    else if (act == ACT_RIGHT || act == ACT_R2) ss_sel += ss_page_rows();
    else if (act == ACT_CONFIRM || act == ACT_START) {
        if (cur->type == ROW_MORE) { ss_tab = cur->kind + 1; ss_sel = ss_scroll = 0; return; }
        push_recent_query(ss_query);
        ss_open_hit(ctx, &ss_top[cur->kind].hits[cur->idx]);
        return;
    } else if (act == ACT_SEC) {   /* Y: the hit's options */
        if (cur->type == ROW_HIT && cur->kind != SK_SETTING) ss_opts_show(&ss_top[cur->kind].hits[cur->idx]);
        return;
    }
    ss_clamp(rows, n);
}

static void on_action(app_ctx_t *ctx, input_action_t act) {
    if (ss_osk_open) osk_on_action(ctx, act);
    else if (ss_opts_open) ss_opts_action(ctx, act);
    else if (!ss_query[0]) landing_action(ctx, act);
    else results_action(ctx, act);
}

static void render(app_ctx_t *ctx, SDL_Renderer *r) { ss_tick(); search_render(ctx, r); }

/* A setting has no options: nothing to show in files. */
static int on_setting(void) {
    static ss_row_t rows[SS_MAX_ROWS];
    int n = ss_rows(rows);
    return ss_sel < n && rows[ss_sel].type == ROW_HIT && rows[ss_sel].kind == SK_SETTING;
}

static const char *hint_text(const app_ctx_t *ctx) {
    if (ss_osk_open) return osk_hint();
    if (!ss_query[0]) return shell_hint_home(ctx, ss_recent_count() ? "[A] Search again  [X] Type  [B] Back" : "[A] Type  [B] Back");
    if (ui_dots() && !ss_opts_open)   /* the tabs show L1 and R1 themselves */
        return shell_hint_home(ctx, ss_total() == 0 ? "[A] Edit search  [B] Back" : on_setting() ? "[A] Open  [X] Edit  [B] Back" : "[A] Open  [Y] Options  [X] Edit  [B] Back");
    if (ss_total() == 0) return shell_hint_home(ctx, "[A] Edit search  [L1/R1] Source  [B] Back");
    if (ss_opts_open) return "[Up/Down] Move  [A] Select  [B] Close";
    if (on_setting()) return shell_hint_home(ctx, "[L1/R1] Source  [A] Open  [X] Edit  [B] Back");
    return shell_hint_home(ctx, "[L1/R1] Source  [A] Open  [Y] Options  [X] Edit  [B] Back");
}

static const char *hint_meta(const app_ctx_t *ctx) {   /* "1 of 5" */
    (void)ctx;
    static ss_row_t rows[SS_MAX_ROWS];
    static char m[24];
    int n = ss_rows(rows);
    if (!ui_dots() || ss_osk_open || ss_opts_open || !ss_query[0] || n < 1) return NULL;
    snprintf(m, sizeof(m), "%d of %d", ss_sel + 1, n);
    return m;
}
static int bare(const app_ctx_t *ctx) { (void)ctx; return ui_dots(); }

static const char *breadcrumb(const app_ctx_t *ctx) {
    (void)ctx;
    return "Search";
}

/* The keyboard panel owns the face buttons, L1/R1 and START while it is up. */
static int modal_open(const app_ctx_t *ctx) {
    (void)ctx;
    return ss_osk_open || ss_opts_open;
}

static const screen_vtable_t g_vtable = {
    .id = DOMAIN_SEARCH, .name = "Search",
    .on_enter = on_enter, .on_action = on_action, .render = render,
    .hint_text = hint_text, .breadcrumb = breadcrumb, .modal_open = modal_open, .hint_meta = hint_meta, .bare = bare,
};

const screen_vtable_t *search_screen_vtable(void) { return &g_vtable; }
