/* SPDX-License-Identifier: AGPL-3.0-only */
/* RGB LED templates and device-state edges (core/leds.h). The helper runs
 * detached and is reaped from leds_frame(); a change while it still runs is
 * coalesced into one more run with the latest state, so nothing blocks the UI
 * and the last state always wins. */
#define _POSIX_C_SOURCE 200809L
#include "core/leds.h"
#include "core/fsx.h"
#include "core/dev_mode.h"
#include "core/prefs.h"
#include "core/sys_hw.h"

#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>


#define LED_BIN "/usr/libexec/pocketos/pocket-led"

/* Soft colours: no searing full white; brightness comes from max_scale. */
static const led_template_t TPL[] = {
    {"Standard", "Goes with the interface", {0, 0, 0, 0, 0}},
    {"Frost",  "Cool ice blue",            {0xA8D8FF, 0xA8D8FF, 0xD6E6FF, 0xD6E6FF, 0x7CC0FF}},
    {"Onyx",   "Warm amber",               {0xFFB04A, 0xFFB04A, 0xFF9440, 0xFF9440, 0xFFC878}},
    {"Smoke",  "Soft grey-violet",         {0xB7A6E6, 0xB7A6E6, 0x9C90C8, 0x9C90C8, 0xCDBFF0}},
    {"Ocean",  "Deep blue and teal",       {0x1E9BFF, 0x1EC8C0, 0x2A6CFF, 0x2A6CFF, 0x4FE0D2}},
    {"Sunset", "Orange into rose",         {0xFF6A3D, 0xFF3D7A, 0xFFA040, 0xFFA040, 0xFF5050}},
    {"Forest", "Moss and leaf green",      {0x3CC85A, 0x3CC85A, 0x8FD14F, 0x8FD14F, 0x2E9E6A}},
    {"Sakura", "Cherry-blossom pink",      {0xFF8FB8, 0xFF8FB8, 0xFFB8D2, 0xFFB8D2, 0xFF6FA0}},
    {"Retro",  "Classic button colours",   {0x3C6EFF, 0xFF3C3C, 0x3CC850, 0xFFD23C, 0xA08CFF}},
    {"Neon",   "Magenta and cyan",         {0xFF2BD6, 0x2BF5FF, 0x9D4BFF, 0x9D4BFF, 0x7CFF2B}},
    {"Candle", "Dim warm glow",            {0xB85A14, 0xB85A14, 0x9A4A10, 0x9A4A10, 0xC8701E}},
    {"Off",    "No lights, saves the most battery", {0, 0, 0, 0, 0}},
    /* Added after "off" so saved indices keep their meaning; the picker shows "off" last (ORDER). */
    /* NextUI writes 440044 with max_scale at 100 (driver max 60); ours scales by light brightness
     * (8 / 20 / 40), which left 44 too faint to mix: same hue at full strength, brightness does the rest. */
    {"NextUI", "NextUI's stock: static purple", {0xFF00FF, 0xFF00FF, 0xFF00FF, 0xFF00FF, 0xFF00FF}},
};
#define NTPL ((int)(sizeof(TPL) / sizeof(TPL[0])))

static const char *const LOWBATT_LBL[LED_LOWBATT_COUNT] = {
    "No change", "Red", "Red", "Amber", "Dim my colours", "Turn lights off"};   /* 2 = old "red steady", now the same as 1 (never offered) */
static const char *const LOWBATT_KEY[LED_LOWBATT_COUNT] = {
    "none", "red_pulse", "red_steady", "amber", "dim", "off"};
static const int SCALE[3] = {8, 20, 40};   /* low / medium / high, driver limit 60 */
static const char *const SCREEN_OFF_KEY[3] = {"off", "dim", "keep"};

#define TPL_OFF 11
static const int ORDER[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, TPL_OFF};   /* picker order: "off" last */

int leds_template_count(void) { return NTPL; }
int leds_template_at(int pos) { return (pos >= 0 && pos < NTPL) ? ORDER[pos] : 0; }
int leds_template_pos(int idx) { for (int i = 0; i < NTPL; ++i) if (ORDER[i] == idx) return i; return 0; }
const led_template_t *leds_template(int idx) { return &TPL[(idx >= 0 && idx < NTPL) ? idx : 0]; }
int leds_template_is_off(int idx) { return idx == TPL_OFF; }
const char *leds_lowbatt_label(int idx) { return LOWBATT_LBL[(idx >= 0 && idx < LED_LOWBATT_COUNT) ? idx : 1]; }

void leds_template_rgb(int idx, int theme_idx, unsigned out[LED_ZONES]) {
    if (idx == LED_TPL_THEME) idx = 1 + ((theme_idx >= 0 && theme_idx < 3) ? theme_idx : 0);   /* frost, onyx, smoke */
    const led_template_t *t = leds_template(idx);
    for (int z = 0; z < LED_ZONES; ++z) out[z] = t->rgb[z];
}

/* ---- helper process ---- */
static pid_t g_pid;
static int   g_pending;
static int   g_screen_off, g_batt;      /* g_batt: 0 ok, 1 low, 2 critical */
static int   g_theme = -1, g_ready;
static int   g_dark;                    /* side switch "lights off" (leds_set_dark) */

static int helper_ok(void) {
    static int ok = -1;
    if (ok < 0) ok = !dev_snapshot_active() && sys_hw_is_handheld() && access(LED_BIN, X_OK) == 0;
    return ok;
}

static void write_conf_to(const char *path, int tpl) {
    const sys_prefs_t *p = prefs_get();
    FILE *fp = fopen(path, "w");
    if (!fp) return;
    unsigned c[LED_ZONES];
    leds_template_rgb(tpl, p->theme_idx, c);
    int b = (p->led_bright >= 0 && p->led_bright < 3) ? p->led_bright : 0;
    int so = (p->led_screenoff >= 0 && p->led_screenoff < 3) ? p->led_screenoff : 0;
    int lb = (p->led_lowbatt >= 0 && p->led_lowbatt < LED_LOWBATT_COUNT) ? p->led_lowbatt : 1;
    fprintf(fp, "# written by PocketOS settings > look > lights; read by pocket-led\n");
    fprintf(fp, "colors=%06X %06X %06X %06X %06X\n", c[0], c[1], c[2], c[3], c[4]);
    /* Always steady: breathe is off for now (the LEDs step visibly when they fade,
     * 2026-12-07); prefs led_effect is kept but ignored. */
    fprintf(fp, "scale=%d\nblink_scale=%d\neffect=4\nduration=4000\n", leds_template_is_off(tpl) ? 0 : SCALE[b], SCALE[b]);
    fprintf(fp, "screen_off=%s\nlow_batt=%s\n", SCREEN_OFF_KEY[so], LOWBATT_KEY[lb]);
    fclose(fp);
}

static void write_conf(int tpl) {
    char dir[512], path[600];
    prefs_dir(dir, sizeof(dir));
    if (!dir[0]) return;
    snprintf(path, sizeof(path), "%s/leds.conf", dir);
    setenv("POCKET_LED_CONF", path, 1);
    write_conf_to(path, tpl);
}

void leds_port_give(const char *dir) {
    char path[600];
    snprintf(path, sizeof(path), "%s/leds-lit.conf", dir);
    write_conf_to(path, prefs_get()->led_template);
    snprintf(path, sizeof(path), "%s/leds-dark.conf", dir);
    write_conf_to(path, TPL_OFF);
}

static pid_t spawn(const char *const argv[]) {
    pid_t pid;
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&fa, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    int rc = fsx_spawn(&pid, argv[0], &fa, (char *const *)argv);
    posix_spawn_file_actions_destroy(&fa);
    return rc == 0 ? pid : 0;
}

static int reap(int block) {   /* 1 = no helper running */
    if (g_pid <= 0) return 1;
    int st;
    pid_t r;
    do r = waitpid(g_pid, &st, block ? 0 : WNOHANG); while (r < 0 && errno == EINTR);
    if (r == 0) return 0;
    g_pid = 0;   /* exited, or reaped elsewhere (ECHILD) */
    return 1;
}

static int g_blink;   /* leds_blink */
static int g_test;    /* leds_test */

static void run_state(void) {
    if (!helper_ok()) return;
    if (!reap(0)) { g_pending = 1; return; }
    g_pending = 0;
    static const char *const BATT[3] = {"ok", "low", "critical"}, *const BLINK[3] = {"0", "f1", "f2"};
    const char *argv[] = {LED_BIN, "state", g_screen_off ? "off" : "on", BATT[g_batt], BLINK[g_blink], NULL};
    const char *test[] = {LED_BIN, "test", NULL};
    g_pid = spawn(g_test ? test : argv);
}

void leds_test(int on) {
    if (on == g_test) return;
    g_test = on;
    run_state();
}

void leds_refresh(void) {
    if (!helper_ok()) return;
    write_conf(g_dark ? TPL_OFF : prefs_get()->led_template);   /* "off" template keeps the low-battery choice */
    run_state();
}

void leds_set_dark(int on) {
    on = on ? 1 : 0;
    if (on == g_dark) return;
    g_dark = on;
    if (g_ready) leds_refresh();   /* before the first frame leds_frame() applies it */
}

int leds_dark(void) { return g_dark; }

void leds_blink(int fkey) {
    if (fkey == g_blink) return;
    g_blink = fkey;
    run_state();
}

void leds_preview(int idx) {
    if (!helper_ok()) return;
    write_conf(idx);
    run_state();
}

static int batt_next(int cur) {
    int pct = -1, chg = 0;
    sys_hw_get_battery(&pct, &chg);   /* cached 5-second sample */
    if (pct < 0 || sys_hw_charger_present()) return 0;
    if (pct <= 5) return 2;
    if (pct <= 10) return cur == 2 && pct < 7 ? 2 : 1;   /* same 10 % / 5 % levels as the toasts */
    if (cur && pct < 12) return cur == 2 ? 1 : cur;      /* +2 % hysteresis before restoring */
    return 0;
}

void leds_frame(int screen_off) {
    if (!helper_ok()) return;
    if (!g_ready) { g_ready = 1; g_theme = prefs_get()->theme_idx; g_batt = batt_next(0); leds_refresh(); }
    int changed = 0;
    screen_off = screen_off ? 1 : 0;
    if (screen_off != g_screen_off) { g_screen_off = screen_off; changed = 1; }
    int b = batt_next(g_batt);
    if (b != g_batt) { g_batt = b; changed = 1; }
    if (prefs_get()->theme_idx != g_theme) {
        g_theme = prefs_get()->theme_idx;
        if (prefs_get()->led_template == LED_TPL_THEME) { leds_refresh(); changed = 0; }
    }
    if (changed || (g_pending && reap(0))) run_state();
    else if (g_pid > 0) reap(0);
}

void leds_sleep(int asleep) {
    if (!helper_ok()) return;
    reap(1);
    const char *argv[] = {LED_BIN, asleep ? "sleep" : "wake", NULL};
    g_pid = spawn(argv);
    if (asleep) reap(1);   /* dark before the SoC suspends */
}
