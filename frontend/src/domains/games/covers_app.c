/* SPDX-License-Identifier: AGPL-3.0-only */
/* Covers (covers_app.h): its three tabs, what the buttons do, and the screen itself. */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/covers_app.h"
#include "domains/games/covers_priv.h"
#include "domains/games/covers_dots.h"
#include "core/ui.h"
#include "domains/games/games_ui.h"
#include "domains/games/games_cover.h"

#include <stdio.h>
#include <string.h>

covers_view_t g_cv = {0, 0, -1, 0, 0, 0};
static unsigned g_fin;   /* fin_gen the to-fix list was read for */
static char g_want[24];  /* the system to focus once the rows are there */

static void on_enter(app_ctx_t *ctx, domain_id_t from) {
    (void)ctx; (void)from;
    g_cv = (covers_view_t){0, 0, -1, 0, 0, 0};
    g_fin = art_job_status()->fin_gen;
    cov_sheet_close();
    art_sync_roots();
    art_conf_reload();
    art_job_refresh_summary();
}

void covers_open(app_ctx_t *ctx) { g_want[0] = '\0'; shell_push(ctx, DOMAIN_COVERS); }

void covers_open_system(app_ctx_t *ctx, const char *folder) {
    /* the unread page of a job for something else would hide the system that was asked for */
    if (cov_state() == CS_DONE && strcmp(art_job_status()->only, folder) != 0) cov_done_seen();
    covers_open(ctx);
    snprintf(g_want, sizeof(g_want), "%s", folder);
}

static void find_wanted(void) {
    static cov_row_t v[COV_ROWS];
    cov_state_t cs = cov_state();
    if (!g_want[0] || cs == CS_LOADING) return;
    int n = cs == CS_IDLE ? cov_rows(v) : 0;
    for (int i = 0; i < n; ++i) if (v[i].kind == CR_SYS && !strcmp(v[i].folder, g_want)) g_cv.cur = i;
    g_want[0] = '\0';
}

static void leave(app_ctx_t *ctx) {
    if (cov_state() == CS_DONE) cov_done_seen();
    art_data_free();
    shell_back(ctx);
}

static void go_on(app_ctx_t *ctx) {
    char err[128];
    if (art_job_resume(err, sizeof(err)) != 0) shell_toast(ctx, err, 1);
}

static void job_action(app_ctx_t *ctx, input_action_t act, int run) {
    int was = g_cv.armed;
    g_cv.armed = 0;
    if (act == ACT_CTX && was) { art_job_stop(); g_cv.scroll = -1; g_cv.cur = 0; }
    else if (act == ACT_CTX) g_cv.armed = 1;
    else if (was) return;   /* another key only takes the question back */
    else if (act == ACT_UP || act == ACT_DOWN) cov_main_scroll(act == ACT_UP ? -1 : 1);
    else if (act == ACT_CONFIRM && run) art_job_pause();
    else if (act == ACT_CONFIRM) go_on(ctx);
}

static void get_one(app_ctx_t *ctx, const cov_row_t *o) {
    const art_summary_t *s = art_job_summary();
    for (int i = 0; i < s->n; ++i) {
        const art_sys_t *y = &s->sys[i];
        if (strcmp(y->folder, o->folder) != 0) continue;
        if (y->games <= y->with_art && !(art_details_wanted() && art_details_left(y) > 0)) shell_toast(ctx, "Every game here has a cover", 0);
        else cov_start(ctx, o->folder, art_auto_scope(o->folder));
        return;
    }
}

static void main_action(app_ctx_t *ctx, input_action_t act) {
    static cov_row_t v[COV_ROWS];
    find_wanted();
    cov_state_t cs = cov_state();
    if (cs == CS_RUN || cs == CS_HOLD) { job_action(ctx, act, cs == CS_RUN); return; }
    int n = cov_rows(v);
    if (n <= 0) return;
    if (g_cv.cur >= n) g_cv.cur = n - 1;
    const cov_row_t *o = &v[g_cv.cur];
    if (ui_list_nav(act, &g_cv.cur, n, 5)) return;
    if (act == ACT_CONFIRM && o->kind == CR_LOOK) { g_cv.tab = CT_FIX; g_cv.fix = 0; }
    else if (act == ACT_CONFIRM && o->kind == CR_GO) {
        if (art_pref_scope() == ART_SCOPE_REPLACE) cov_sheet_ask(CH_ASK_REPLACE, NULL);
        else cov_start(ctx, NULL, art_auto_scope(NULL));
    }
    else if (act == ACT_CONFIRM && o->kind == CR_SYS) get_one(ctx, o);
    else if (act == ACT_SEC && o->kind == CR_SYS) cov_sheet_sys(o->folder);
}

static int overlay(void) { return art_fix_is_open() || cov_sheet_shown() != CH_NONE; }

static void on_action(app_ctx_t *ctx, input_action_t act) {
    if (art_fix_is_open()) { art_fix_action(ctx, act); return; }
    if (cov_sheet_shown() != CH_NONE) { cov_sheet_action(ctx, act); return; }
    if (act == ACT_BACK) { if (g_cv.armed) g_cv.armed = 0; else leave(ctx); return; }
    if (cov_state() == CS_NONE) return;
    if (act == ACT_L1 || act == ACT_R1) {
        g_cv.tab = (g_cv.tab + (act == ACT_R1 ? 1 : CT_COUNT - 1)) % CT_COUNT;
        g_cv.armed = 0;
        g_cv.scroll = -1;
        return;
    }
    if (g_cv.tab == CT_MAIN) main_action(ctx, act);
    else if (g_cv.tab == CT_FIX) cov_fix_action(ctx, act);
    else cov_opts_action(ctx, act);
}

static void middle(app_ctx_t *ctx, SDL_Renderer *r, const char *head, const char *text) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = ui_console(), px = con ? ui_px(32) : 26, bp = con ? ui_px(24) : 18;
    font_draw_center(f, r, head, SCREEN_W / 2, kb_ty(350, px), px, FONT_SEMIBOLD, th->text);
    if (text) font_draw_center(f, r, text, SCREEN_W / 2, kb_ty(350 + px / 2 + bp / 2 + 18, bp), bp, FONT_MEDIUM, th->muted);
}

static void body(app_ctx_t *ctx, SDL_Renderer *r) {
    if (ui_dots()) { cov_dots_body(ctx, r); return; }
    cov_state_t cs = cov_state();
    if (cs == CS_NONE) { middle(ctx, r, "No games yet", "Put games in the roms folder of your card. Their covers come from here."); return; }
    char fix[32] = "To fix", c[24];
    int n = cov_to_fix();
    if (n > 0) { art_fmt_count(c, sizeof(c), n); snprintf(fix, sizeof(fix), "To fix %s", c); }
    const char *lb[CT_COUNT] = {"Covers", fix, "Options"};
    gui_tabs(r, app_font(ctx), app_theme(ctx), lb, CT_COUNT, g_cv.tab);
    if (g_cv.tab == CT_FIX) {
        if (art_data_ready() < 0) art_data_load();
        if (art_data_ready() == 1 && art_data_count() == 0) middle(ctx, r, "Nothing to fix", "Games without a match show up here");
        else if (art_data_ready() == 1) cov_fix_draw(ctx, r);
        else middle(ctx, r, "Looking at the card\xE2\x80\xA6", NULL);
    } else if (g_cv.tab == CT_OPTS) cov_opts_draw(ctx, r);
    else if (cs == CS_LOADING) middle(ctx, r, "Looking at the card\xE2\x80\xA6", NULL);
    else cov_main_draw(ctx, r);
}

static void render(app_ctx_t *ctx, SDL_Renderer *r) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    games_cover_begin_frame();
    cov_sheet_poll(ctx);
    find_wanted();
    art_fix_poll(ctx);
    if (g_fin != art_job_status()->fin_gen) { g_fin = art_job_status()->fin_gen; art_data_reload(); }   /* a job ended */
    int ov = overlay();
    if (ov) kb_focus_suppress(1);
    body(ctx, r);
    if (ov) kb_focus_suppress(0);
    if (cov_sheet_shown() != CH_NONE) cov_sheet_render(ctx, r);
    if (art_fix_is_open()) art_fix_render(ctx, r);
}

static const char *main_hint(void) {
    static cov_row_t v[COV_ROWS];
    cov_state_t cs = cov_state();
    const art_status_t *st = art_job_status();
    if (g_cv.armed && (cs == CS_RUN || cs == CS_HOLD)) return "[X] Press again to stop  [B] Keep going";
    if (cs == CS_RUN) return "[A] Pause  [X] Stop  [B] Leave, it goes on";
    if (cs == CS_HOLD) return st->state == ART_ERROR || st->why == ART_WHY_WIFI || st->why == ART_WHY_BUSY ? "[A] Try again  [X] Stop  [B] Back" : "[A] Go on  [X] Stop  [B] Back";
    int n = cov_rows(v), i = g_cv.cur < n ? g_cv.cur : n - 1;
    if (n <= 0 || v[i].kind == CR_JOB || v[i].kind == CR_GAME) return "[B] Back";
    return v[i].kind == CR_LOOK ? "[A] Look  [B] Back" : v[i].kind == CR_GO ? "[A] Start  [B] Back" : !v[i].todo ? "[Y] Options  [B] Back" : "[A] Get missing  [Y] Options  [B] Back";
}

static const char *hint_text(const app_ctx_t *ctx) {
    (void)ctx;
    if (art_fix_is_open()) return art_fix_hint();
    if (cov_sheet_shown() != CH_NONE) return cov_sheet_hint();
    if (cov_state() == CS_NONE) return "[B] Back";
    if (g_cv.tab == CT_FIX) return art_data_ready() == 1 && art_data_count() > 0 ? "[A] Open  [B] Back" : "[B] Back";
    return g_cv.tab == CT_OPTS ? cov_opts_hint() : main_hint();
}

static const char *hint_meta(const app_ctx_t *ctx) {
    static cov_row_t v[COV_ROWS];
    static char m[40];
    (void)ctx;
    int n = 0, i = 0;
    if (overlay()) return NULL;
    if (g_cv.tab == CT_MAIN && cov_state() == CS_IDLE) { n = cov_rows(v); i = g_cv.cur; }
    else if (g_cv.tab == CT_FIX && art_data_ready() == 1) { n = art_data_count(); i = g_cv.fix; }
    if (ui_dots() && n <= 0 && cov_one()) {   /* no top band there: which system */
        art_sys_name(art_job_status()->only, m, sizeof(m));
        return m;
    }
    if (n <= 0) return NULL;
    snprintf(m, sizeof(m), ui_dots() ? "%d of %d" : "%d / %d", (i < n ? i : n - 1) + 1, n);
    return m;
}

static const char *breadcrumb(const app_ctx_t *ctx) { 
    static char b[64];
    char nm[48];
    (void)ctx;
    if (!cov_one()) return "Covers";
    art_sys_name(art_job_status()->only, nm, sizeof(nm));
    snprintf(b, sizeof(b), "Covers / %s", nm);
    return b;
}
static int bare(const app_ctx_t *ctx) { (void)ctx; return ui_dots(); }
static int modal_open(const app_ctx_t *ctx) { (void)ctx; return overlay(); }

static const screen_vtable_t g_vtable = {
    .id = DOMAIN_COVERS,
    .name = "Covers",
    .on_enter = on_enter,
    .on_action = on_action,
    .render = render,
    .hint_text = hint_text,
    .breadcrumb = breadcrumb,
    .modal_open = modal_open,
    .hint_meta = hint_meta,
    .bare = bare,
};

const screen_vtable_t *covers_app_vtable(void) { return &g_vtable; }
