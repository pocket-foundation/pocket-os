/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd user configuration (see input_conf.h). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "input_conf.h"

#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const k_hk_keys[HK_COUNT] = {"quit", "brightness_down", "brightness_up", "play_pause", "screenshot"};

int pin_by_name(const char *name) {
    for (int i = 0; i < PIN_COUNT; ++i)
        if (strcmp(g_pins[i].name, name) == 0) return i;
    return -1;
}

static const char *conf_dir(void) {
    const char *d = getenv("POCKETOS_CONF_DIR");
    return (d && d[0]) ? d : "/mnt/SD1/.pocketos";
}

void input_conf_defaults(input_conf_t *c) {
    memset(c, 0, sizeof(*c));
    i2c_stick_cal_default(&c->left);
    i2c_stick_cal_default(&c->right);
    for (int i = 0; i < PIN_REMAPPABLE; ++i) c->remap[i] = g_pins[i].code;
    c->modifier = PIN_MENU;
    c->quit_hold = 0;
    c->bright_mod_vol = 1;
    c->bind[HK_QUIT] = (hk_bind_t){HKB_CHORD, PIN_START};
    c->bind[HK_BRIGHT_DOWN] = (hk_bind_t){HKB_OFF, -1};   /* f1 / f2 ship free: the UI's screens use them */
    c->bind[HK_BRIGHT_UP] = (hk_bind_t){HKB_OFF, -1};
    c->bind[HK_PLAY_PAUSE] = (hk_bind_t){HKB_OFF, -1};
    c->bind[HK_SCREENSHOT] = (hk_bind_t){HKB_OFF, -1};
}

int input_conf_bind_is_default(hk_action_t a, const hk_bind_t *b) {
    input_conf_t d;
    input_conf_defaults(&d);
    return b->kind == d.bind[a].kind && (b->kind == HKB_OFF || b->pin == d.bind[a].pin);
}

/* Calls fn(key, value) for each "key=value" line; '#' starts a comment. */
static void each_line(const char *file, void (*fn)(input_conf_t *, const char *, const char *), input_conf_t *c) {
    char path[512], line[160];
    snprintf(path, sizeof(path), "%s/%s", conf_dir(), file);
    FILE *f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        char *h = strchr(line, '#');
        if (h) *h = '\0';
        char *k = line, *v = strchr(line, '=');
        if (!v) continue;
        *v++ = '\0';
        while (*k == ' ' || *k == '\t') ++k;
        while (*v == ' ' || *v == '\t') ++v;
        for (char *e = k + strlen(k); e > k && (e[-1] == ' ' || e[-1] == '\t'); ) *--e = '\0';
        for (char *e = v + strlen(v); e > v && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\n' || e[-1] == '\r'); ) *--e = '\0';
        if (*k) fn(c, k, v);
    }
    fclose(f);
}

static int pair(const char *v, int *a, int *b) {
    return sscanf(v, "%d,%d", a, b) == 2 && *a >= 0 && *a <= (int)STICK_RAW_MAX &&
           *b >= 0 && *b <= (int)STICK_RAW_MAX;
}

static void on_stick(input_conf_t *c, const char *k, const char *v) {
    stick_cal_t *s = strncmp(k, "left_", 5) == 0 ? &c->left : strncmp(k, "right_", 6) == 0 ? &c->right : NULL;
    if (!s) return;
    const char *f = strchr(k, '_') + 1;
    int a, b;
    if (!strcmp(f, "center") && pair(v, &a, &b)) { s->center_x = a; s->center_y = b; }
    else if (!strcmp(f, "min") && pair(v, &a, &b)) { s->min_x = a; s->min_y = b; }
    else if (!strcmp(f, "max") && pair(v, &a, &b)) { s->max_x = a; s->max_y = b; }
    else if (!strcmp(f, "deadzone") && sscanf(v, "%d", &a) == 1 && a >= 0 && a <= 800) s->deadzone = a;
    else fprintf(stderr, "pocket-inputd: sticks.conf: ignored %s=%s\n", k, v);
}

/* A calibration that cannot be right (centre outside the range, a range under a
 * quarter of the travel) falls back to the defaults for that stick. */
static void check_stick(stick_cal_t *s, const char *name) {
    /* 0..4095 is the old factory default the UI wrote out, not a measurement. */
    if (s->min_x == 0 && s->min_y == 0 && s->max_x == (int)STICK_RAW_MAX && s->max_y == (int)STICK_RAW_MAX) {
        s->min_x = s->center_x - DEV_STICK_TRAVEL; s->max_x = s->center_x + DEV_STICK_TRAVEL;
        s->min_y = s->center_y - DEV_STICK_TRAVEL; s->max_y = s->center_y + DEV_STICK_TRAVEL;
    }
    int ok = s->min_x < s->center_x && s->center_x < s->max_x && s->min_y < s->center_y &&
             s->center_y < s->max_y && s->max_x - s->min_x >= 1024 && s->max_y - s->min_y >= 1024;
    if (ok) return;
    fprintf(stderr, "pocket-inputd: sticks.conf: %s stick calibration out of range, using defaults\n", name);
    int dz = s->deadzone;
    i2c_stick_cal_default(s);
    s->deadzone = dz;
}

static void on_button(input_conf_t *c, const char *k, const char *v) {
    int from = pin_by_name(k), to = pin_by_name(v);
    if (from < 0 || from >= PIN_REMAPPABLE || to < 0 || to >= PIN_REMAPPABLE) {
        fprintf(stderr, "pocket-inputd: buttons.conf: ignored %s=%s\n", k, v);
        return;
    }
    c->remap[from] = g_pins[to].code;
}

static int parse_bind(const char *v, hk_bind_t *b) {
    if (!strcmp(v, "off")) { *b = (hk_bind_t){HKB_OFF, -1}; return 0; }
    int chord = strncmp(v, "mod+", 4) == 0;
    int p = pin_by_name(chord ? v + 4 : v);
    if (p < 0 || p == PIN_FN) return -1;
    if (!chord && p != PIN_F1 && p != PIN_F2 && p != PIN_HOME) return -1;   /* game buttons need the modifier */
    *b = (hk_bind_t){chord ? HKB_CHORD : HKB_SINGLE, p};
    return 0;
}

static int g_fkeys_seen;   /* fkeys=free: the file was written since f1 / f2 ship unbound */

static void on_hotkey(input_conf_t *c, const char *k, const char *v) {
    if (!strcmp(k, "modifier")) {
        int p = pin_by_name(v);
        if (p == PIN_MENU || p == PIN_SELECT || p == PIN_HOME || p == PIN_F1 || p == PIN_L3 || p == PIN_R3) c->modifier = p;
        else fprintf(stderr, "pocket-inputd: hotkeys.conf: bad modifier %s\n", v);
        return;
    }
    if (!strcmp(k, "fkeys")) { g_fkeys_seen = 1; return; }
    if (!strcmp(k, "hold_quits")) { c->quit_hold = !strcmp(v, "on"); return; }
    if (!strcmp(k, "brightness_menu_vol")) { c->bright_mod_vol = !strcmp(v, "on"); return; }
    for (int a = 0; a < HK_COUNT; ++a) {
        if (strcmp(k, k_hk_keys[a]) != 0) continue;
        if (parse_bind(v, &c->bind[a]) < 0) fprintf(stderr, "pocket-inputd: hotkeys.conf: bad binding %s=%s\n", k, v);
        return;
    }
}

/* The UI refuses collisions before saving; this only keeps a hand-edited file
 * from firing two actions on one press: a later duplicate is switched off. */
static void check_hotkeys(input_conf_t *c) {
    for (int a = 0; a < HK_COUNT; ++a) {
        hk_bind_t *b = &c->bind[a];
        if (b->kind == HKB_OFF) continue;
        int bad = b->pin == c->modifier ||   /* modifier + vol is brightness */
                  (c->bright_mod_vol && b->kind == HKB_CHORD && (b->pin == PIN_VOLUP || b->pin == PIN_VOLDN));
        for (int o = 0; o < a && !bad; ++o)
            bad = c->bind[o].kind != HKB_OFF && c->bind[o].pin == b->pin &&
                  (c->bind[o].kind == b->kind || c->bind[o].kind == HKB_SINGLE || b->kind == HKB_SINGLE);
        if (bad) {
            fprintf(stderr, "pocket-inputd: hotkeys.conf: %s collides, switched off\n", k_hk_keys[a]);
            *b = (hk_bind_t){HKB_OFF, -1};
        }
    }
    if (c->bind[HK_QUIT].kind == HKB_OFF) c->quit_hold = 1;   /* there must be a way out of a port */
    if (c->quit_hold && c->modifier != PIN_MENU && c->modifier != PIN_HOME) c->quit_hold = 0;
}

void input_conf_load(input_conf_t *c) {
    input_conf_defaults(c);
    each_line("sticks.conf", on_stick, c);
    check_stick(&c->left, "left");
    check_stick(&c->right, "right");
    input_conf_t d;
    input_conf_defaults(&d);
    each_line("buttons.conf", on_button, c);
    int has_a = 0, has_b = 0;   /* confirm and back must stay reachable */
    for (int i = 0; i < PIN_REMAPPABLE; ++i) {
        has_a |= c->remap[i] == BTN_EAST;
        has_b |= c->remap[i] == BTN_SOUTH;
    }
    if (!has_a || !has_b) {
        fprintf(stderr, "pocket-inputd: buttons.conf leaves no a or no b, using the default layout\n");
        memcpy(c->remap, d.remap, sizeof(c->remap));
    }
    g_fkeys_seen = 0;
    each_line("hotkeys.conf", on_hotkey, c);
    if (!g_fkeys_seen) {   /* older file: its f1 / f2 brightness was the old factory setting */
        if (c->bind[HK_BRIGHT_DOWN].kind == HKB_SINGLE && c->bind[HK_BRIGHT_DOWN].pin == PIN_F1) c->bind[HK_BRIGHT_DOWN] = (hk_bind_t){HKB_OFF, -1};
        if (c->bind[HK_BRIGHT_UP].kind == HKB_SINGLE && c->bind[HK_BRIGHT_UP].pin == PIN_F2) c->bind[HK_BRIGHT_UP] = (hk_bind_t){HKB_OFF, -1};
    }
    check_hotkeys(c);
}
