/* SPDX-License-Identifier: AGPL-3.0-only */
/* First-boot setup wizard (REQ §28.1): welcome -> interface (console ui by
 * default, modern ui) -> theme -> wi-fi -> date & time
 * -> controls -> done. Y skips the whole setup on welcome and the wi-fi and
 * date & time steps (the other steps already have a choice made), B goes back a
 * step, A goes on. It reuses the settings panels: the wi-fi panel (settings_net.c) and
 * the date / time / zone editors (settings_time_edit.c) open over it. Shown
 * once: shell/first_boot.c opens it while <prefs dir>/setup-done is missing
 * (an existing settings.conf counts as done), "start using PocketOS" writes
 * the flag. English only for now. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_setup.h"
#include "domains/settings/settings_sys.h"
#include "domains/settings/settings_priv.h"
#include "domains/settings/settings_net.h"
#include "domains/settings/settings_screen.h"
#include "domains/settings/ctrl_conf.h"
#include "core/dev_mode.h"
#include "core/prefs.h"

#include <stdio.h>
#include <string.h>

static setup_state_t g_s;

const setup_state_t *setup_state(void) { return &g_s; }
int setup_wifi_ok(void) { return settings_net_available() && settings_net_bar_level() != -1; }

static int theme_index(const app_ctx_t *ctx) {
    for (int i = 0; i < THEME_COUNT; ++i) if (strcmp(THEMES[i].name, app_theme(ctx)->name) == 0) return i;
    return 0;
}

static int remap_swapped(void) {
    ctrl_remap_t m;
    ctrl_remap_load(&m);
    return m.fn[CP_A] == CP_B && m.fn[CP_B] == CP_A;
}

/* Focus a step lands on. */
static void enter(int step) {
    g_s.step = step;
    g_s.sel = 0;
    if (step == ST_UI) g_s.sel = prefs_get()->ui_mode;
    if (step == ST_THEME) g_s.sel = -1;          /* resolved against the live theme on first use */
    if (step == ST_CONTROLS) g_s.sel = g_s.swap;
    if (step == ST_WIFI && (!setup_wifi_ok() || settings_net_bar_level() >= 1)) g_s.sel = 1;
    if (step == ST_TIME) g_s.sel = SU_TIME_ROWS; /* "next" */
}

void setup_open(void) {
    memset(&g_s, 0, sizeof(g_s));
    g_s.swap = remap_swapped();
    enter(ST_WELCOME);
}

void settings_open_setup(app_ctx_t *ctx) { settings_sys_open(ctx, SYS_SETUP); }

static void apply_theme(app_ctx_t *ctx, int idx) {
    for (int guard = 0; guard < THEME_COUNT && theme_index(ctx) != idx; ++guard) app_cycle_theme(ctx);
}

/* The whole system switches as the focus moves (like the theme step). */
static void apply_ui(int mode) {
    sys_prefs_t p = *prefs_get();
    if (p.ui_mode == mode) return;
    p.ui_mode = mode;
    sys_hw_prefs_save(&p);
}

static void apply_layout(void) {
    if (remap_swapped() == g_s.swap) return;
    ctrl_remap_t m;
    ctrl_remap_load(&m);
    if (g_s.swap) { m.fn[CP_A] = CP_B; m.fn[CP_B] = CP_A; }
    else ctrl_remap_default(&m);
    if (ctrl_remap_save(&m) == 0) ctrl_notify_inputd();
}

static void finish(app_ctx_t *ctx) {
    char d[480], p[512];
    prefs_dir(d, sizeof(d));
    snprintf(p, sizeof(p), "%s/setup-done", d);
    if (!dev_snapshot_active() && d[0]) {
        FILE *fp = fopen(p, "w");
        if (fp) { fputs("1\n", fp); fclose(fp); }
    }
    shell_goto(ctx, DOMAIN_HOME);
    shell_toast(ctx, "Welcome to PocketOS", 0);
}

static void time_row(app_ctx_t *ctx, int row) {
    (void)ctx;
    if (row == 0) settings_time_open(TE_TZ);
    else if (row == 1) settings_time_open(TE_DATE);
    else if (row == 2) settings_time_open(TE_TIME);
    else if (row == 3) {
        sys_prefs_t p = *prefs_get();
        p.time_24h = !p.time_24h;
        sys_hw_prefs_save(&p);
    }
}

/* 1 = still open. */
int setup_on_action(app_ctx_t *ctx, input_action_t act) {
    if (g_s.step == ST_THEME && g_s.sel < 0) g_s.sel = theme_index(ctx);
    if (act == ACT_BACK) {
        if (g_s.step > ST_WELCOME) enter(g_s.step - 1);
        return 1;
    }
    if (act == ACT_SEC) {   /* skip: welcome = the whole setup; wi-fi and date & time = this step */
        if (g_s.step == ST_WELCOME) enter(ST_DONE);
        else if (g_s.step == ST_WIFI || g_s.step == ST_TIME) enter(g_s.step + 1);
        return 1;
    }
    switch (g_s.step) {
    case ST_WELCOME:
        if (act == ACT_CONFIRM) enter(ST_UI);
        break;
    case ST_UI:
        if (act == ACT_LEFT || act == ACT_RIGHT) { g_s.sel = act == ACT_RIGHT; apply_ui(g_s.sel); }
        else if (act == ACT_CONFIRM) { apply_ui(g_s.sel); enter(ST_THEME); }
        break;
    case ST_THEME:
        if (act == ACT_LEFT && g_s.sel > 0) apply_theme(ctx, --g_s.sel);
        else if (act == ACT_RIGHT && g_s.sel < THEME_COUNT - 1) apply_theme(ctx, ++g_s.sel);
        else if (act == ACT_CONFIRM) enter(ST_WIFI);
        break;
    case ST_WIFI:
        if (act == ACT_LEFT && setup_wifi_ok()) g_s.sel = 0;
        else if (act == ACT_RIGHT) g_s.sel = 1;
        else if (act == ACT_CONFIRM) {
            if (g_s.sel == 0 && setup_wifi_ok()) settings_net_open_wifi(ctx);
            else enter(ST_TIME);
        }
        break;
    case ST_TIME:
        if (act == ACT_UP && g_s.sel > 0) --g_s.sel;
        else if (act == ACT_DOWN && g_s.sel < SU_TIME_ROWS) ++g_s.sel;
        else if (act == ACT_CONFIRM) {
            if (g_s.sel == SU_TIME_ROWS) enter(ST_CONTROLS);
            else time_row(ctx, g_s.sel);
        }
        break;
    case ST_CONTROLS:
        if (act == ACT_LEFT) g_s.sel = g_s.swap = 0;
        else if (act == ACT_RIGHT) g_s.sel = g_s.swap = 1;
        else if (act == ACT_CONFIRM) { apply_layout(); enter(ST_DONE); }
        break;
    case ST_DONE:
        if (act == ACT_CONFIRM) { finish(ctx); return 0; }
        break;
    default: break;
    }
    return 1;
}

void setup_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (g_s.step == ST_THEME && g_s.sel < 0) g_s.sel = theme_index(ctx);
    setup_draw_step(ctx, r, &g_s);
}

const char *setup_hint(void) {
    switch (g_s.step) {
    case ST_WELCOME:  return "[A] Start  [Y] Skip setup";
    case ST_UI:       return "[Left/Right] Choose  [A] Next  [B] Back";
    case ST_THEME:    return "[Left/Right] Theme  [A] Next  [B] Back";
    case ST_WIFI:     return "[Left/Right] Choose  [A] OK  [Y] Skip  [B] Back";
    case ST_TIME:     return "[Up/Down] Choose  [A] OK  [Y] Skip  [B] Back";
    case ST_CONTROLS: return "[Left/Right] Layout  [A] Next  [B] Back";
    default:          return "[A] Start  [B] Back";
    }
}
