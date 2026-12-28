/* SPDX-License-Identifier: AGPL-3.0-only */
/* Controls configuration files shared with pocket-inputd (ctrl_conf.h). */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/ctrl_conf.h"
#include "core/dev_mode.h"
#include "core/prefs.h"
#include "core/sys_hw.h"
#include "core/fsx.h"

#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>

const char *const ctrl_pin_name[CP_COUNT] = {
    "a", "b", "x", "y", "l1", "r1", "l2", "r2", "l3", "r3", "select", "start",
    "menu", "vol-", "vol+", "f1", "f2", "home", "up", "down", "left", "right",
};
const char *const ctrl_hk_label[HKA_COUNT] = {"Quit port", "Brightness down", "Brightness up", "Play / pause", "Screenshot"};
const char *ctrl_pin_show(int pin) {
    static char b[4][8];
    static int at;
    char *o = b[at++ & 3];
    snprintf(o, sizeof(b[0]), "%s", pin >= 0 && pin < CP_COUNT ? ctrl_pin_name[pin] : "");
    if (o[0] >= 'a' && o[0] <= 'z') o[0] = (char)(o[0] - 32);
    return o;
}

static const char *const k_hk_key[HKA_COUNT] = {"quit", "brightness_down", "brightness_up", "play_pause", "screenshot"};
static const int k_mods[] = {CP_MENU, CP_HOME, CP_F1, CP_SELECT, CP_L3, CP_R3};
#define MOD_N ((int)(sizeof(k_mods) / sizeof(k_mods[0])))

static int g_fkeys_seen;   /* hotkeys.conf has fkeys=free (written since F1 / F2 ship unbound) */
static int g_home_cached = -1; /* ctrl_home_is_hotkey */

static int pin_named(const char *s) {
    for (int i = 0; i < CP_COUNT; ++i) if (strcmp(ctrl_pin_name[i], s) == 0) return i;
    return -1;
}

static void path_of(const char *file, char *out, size_t cap) {
    char dir[512];
    prefs_dir(dir, sizeof(dir));
    snprintf(out, cap, "%.500s/%s", dir[0] ? dir : "/tmp", file);
}

/* "key=value" lines; '#' comments; blanks trimmed. */
static void each_line(const char *file, void (*fn)(void *, const char *, const char *), void *ud) {
    char path[560], line[160];
    path_of(file, path, sizeof(path));
    FILE *f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        char *h = strchr(line, '#');
        if (h) *h = '\0';
        char *k = line, *v = strchr(line, '=');
        if (!v) continue;
        *v++ = '\0';
        while (*k == ' ') ++k;
        while (*v == ' ') ++v;
        for (char *e = k + strlen(k); e > k && e[-1] == ' '; ) *--e = '\0';
        for (char *e = v + strlen(v); e > v && (e[-1] == ' ' || e[-1] == '\n' || e[-1] == '\r'); ) *--e = '\0';
        if (*k) fn(ud, k, v);
    }
    fclose(f);
}

static FILE *open_write(const char *file, fsx_out_t *o) {
    char dst[600];
    if (dev_snapshot_active()) return NULL;   /* snapshots never save */
    path_of(file, dst, sizeof(dst));
    return fsx_begin(o, dst);
}

/* ---------------- sticks ---------------- */

void ctrl_stick_default(ctrl_stick_t *s) {
    *s = (ctrl_stick_t){2048, 2048, 2048 - CTRL_TRAVEL, 2048 + CTRL_TRAVEL, 2048 - CTRL_TRAVEL, 2048 + CTRL_TRAVEL, CTRL_DZ_DEF};
}

static void on_stick(void *ud, const char *k, const char *v) {
    ctrl_stick_t *st = ud;
    ctrl_stick_t *s = !strncmp(k, "left_", 5) ? &st[0] : !strncmp(k, "right_", 6) ? &st[1] : NULL;
    if (!s) return;
    const char *f = strchr(k, '_') + 1;
    int a, b;
    int two = sscanf(v, "%d,%d", &a, &b) == 2 && a >= 0 && b >= 0 && a <= CTRL_RAW_MAX && b <= CTRL_RAW_MAX;
    if (!strcmp(f, "center") && two) { s->cx = a; s->cy = b; }
    else if (!strcmp(f, "min") && two) { s->minx = a; s->miny = b; }
    else if (!strcmp(f, "max") && two) { s->maxx = a; s->maxy = b; }
    else if (!strcmp(f, "deadzone") && sscanf(v, "%d", &a) == 1 && a >= 0 && a <= 800) s->dz = a;
}

static int stick_sane(const ctrl_stick_t *s) {
    return s->minx < s->cx && s->cx < s->maxx && s->miny < s->cy && s->cy < s->maxy &&
           s->maxx - s->minx >= 1024 && s->maxy - s->miny >= 1024;
}

void ctrl_sticks_load(ctrl_stick_t st[2]) {
    ctrl_stick_default(&st[0]);
    ctrl_stick_default(&st[1]);
    each_line("sticks.conf", on_stick, st);
    for (int i = 0; i < 2; ++i) {   /* 0..4095 = the old factory default written out, not a measurement */
        ctrl_stick_t *s = &st[i];
        if (s->minx == 0 && s->miny == 0 && s->maxx == CTRL_RAW_MAX && s->maxy == CTRL_RAW_MAX) {
            s->minx = s->cx - CTRL_TRAVEL; s->maxx = s->cx + CTRL_TRAVEL;
            s->miny = s->cy - CTRL_TRAVEL; s->maxy = s->cy + CTRL_TRAVEL;
        }
    }
    for (int i = 0; i < 2; ++i)
        if (!stick_sane(&st[i])) { int dz = st[i].dz; ctrl_stick_default(&st[i]); st[i].dz = dz; }
}

int ctrl_sticks_save(const ctrl_stick_t st[2]) {
    fsx_out_t o;
    FILE *f = open_write("sticks.conf", &o);
    if (!f) return -1;
    fprintf(f, "# PocketOS stick calibration (settings > buttons > calibrate sticks)\n");
    for (int i = 0; i < 2; ++i) {
        const char *n = i ? "Right" : "Left";
        const ctrl_stick_t *s = &st[i];
        fprintf(f, "%s_center=%d,%d\n%s_min=%d,%d\n%s_max=%d,%d\n%s_deadzone=%d\n",
                n, s->cx, s->cy, n, s->minx, s->miny, n, s->maxx, s->maxy, n, s->dz);
    }
    return fsx_commit(&o, 0);
}

static float axis_norm(int raw, int c, int lo, int hi) {
    int span = raw >= c ? hi - c : c - lo;
    if (span < 256) span = 2047;
    return (float)(raw - c) / (float)span;
}

void ctrl_stick_scale(const ctrl_stick_t *s, int rx, int ry, float *ox, float *oy) {
    float dx = -axis_norm(rx, s->cx, s->minx, s->maxx), dy = -axis_norm(ry, s->cy, s->miny, s->maxy);
    float mag = sqrtf(dx * dx + dy * dy), dz = (float)s->dz / 2047.5f;
    if (mag <= dz || dz >= CTRL_EDGE) { *ox = *oy = 0.0f; return; }
    float n = (mag - dz) / (CTRL_EDGE - dz);
    if (n > 1.0f) n = 1.0f;
    *ox = dx / mag * n;
    *oy = dy / mag * n;
}

/* ---------------- buttons ---------------- */

void ctrl_remap_default(ctrl_remap_t *m) {
    for (int i = 0; i < CTRL_REMAP_N; ++i) m->fn[i] = i;
}

static void on_button(void *ud, const char *k, const char *v) {
    ctrl_remap_t *m = ud;
    int from = pin_named(k), to = pin_named(v);
    if (from >= 0 && from < CTRL_REMAP_N && to >= 0 && to < CTRL_REMAP_N) m->fn[from] = to;
}

int ctrl_remap_valid(const ctrl_remap_t *m) {
    int a = 0, b = 0;
    for (int i = 0; i < CTRL_REMAP_N; ++i) { a |= m->fn[i] == CP_A; b |= m->fn[i] == CP_B; }
    return a && b;
}

void ctrl_remap_load(ctrl_remap_t *m) {
    ctrl_remap_default(m);
    each_line("buttons.conf", on_button, m);
    if (!ctrl_remap_valid(m)) ctrl_remap_default(m);   /* pocket-inputd does the same */
}

int ctrl_remap_is_default(const ctrl_remap_t *m) {
    for (int i = 0; i < CTRL_REMAP_N; ++i) if (m->fn[i] != i) return 0;
    return 1;
}

int ctrl_remap_save(const ctrl_remap_t *m) {
    fsx_out_t o;
    FILE *f = open_write("buttons.conf", &o);
    if (!f) return -1;
    fprintf(f, "# PocketOS button mapping: physical=function (settings > buttons > button mapping)\n");
    for (int i = 0; i < CTRL_REMAP_N; ++i) fprintf(f, "%s=%s\n", ctrl_pin_name[i], ctrl_pin_name[m->fn[i]]);
    return fsx_commit(&o, 0);
}

void ctrl_swap_move(void) {
    sys_prefs_t p = *prefs_get();
    if (p.swap_moved || dev_snapshot_active()) return;
    ctrl_remap_t m;
    ctrl_remap_load(&m);
    if (m.fn[CP_A] == CP_B && m.fn[CP_B] == CP_A) {
        m.fn[CP_A] = CP_A;
        m.fn[CP_B] = CP_B;
        if (ctrl_remap_save(&m) != 0) return;   /* tried again at the next start */
        ctrl_notify_inputd();
        p.swap_ab = 1;
    }
    p.swap_moved = 1;
    sys_hw_prefs_save(&p);
}

/* ---------------- hotkeys ---------------- */

void ctrl_hotkeys_default(ctrl_hotkeys_t *h) {
    h->modifier = CP_MENU;
    h->quit_hold = 0;
    h->bright_vol = 1;
    h->b[HKA_QUIT] = (ctrl_bind_t){HKB_CHORD, CP_START};
    h->b[HKA_BDOWN] = (ctrl_bind_t){HKB_OFF, -1};   /* f1 / f2 ship free (2026-12-09): screens use them */
    h->b[HKA_BUP] = (ctrl_bind_t){HKB_OFF, -1};
    h->b[HKA_PLAY] = (ctrl_bind_t){HKB_OFF, -1};
    h->b[HKA_SHOT] = (ctrl_bind_t){HKB_OFF, -1};
}

static int is_single_key(int p) { return p == CP_F1 || p == CP_F2 || p == CP_HOME; }

static void on_hotkey(void *ud, const char *k, const char *v) {
    ctrl_hotkeys_t *h = ud;
    if (!strcmp(k, "modifier")) {
        int p = pin_named(v);
        for (int i = 0; i < MOD_N; ++i) if (k_mods[i] == p) h->modifier = p;
        return;
    }
    if (!strcmp(k, "fkeys")) { g_fkeys_seen = 1; return; }
    if (!strcmp(k, "hold_quits")) { h->quit_hold = !strcmp(v, "on"); return; }
    if (!strcmp(k, "brightness_menu_vol")) { h->bright_vol = !strcmp(v, "on"); return; }
    for (int a = 0; a < HKA_COUNT; ++a) {
        if (strcmp(k, k_hk_key[a]) != 0) continue;
        if (!strcmp(v, "off")) { h->b[a] = (ctrl_bind_t){HKB_OFF, -1}; return; }
        int chord = !strncmp(v, "mod+", 4), p = pin_named(chord ? v + 4 : v);
        if (p >= 0 && (chord || is_single_key(p))) h->b[a] = (ctrl_bind_t){chord ? HKB_CHORD : HKB_SINGLE, p};
        return;
    }
}

void ctrl_hotkeys_load(ctrl_hotkeys_t *h) {
    ctrl_hotkeys_default(h);
    g_fkeys_seen = 0;
    each_line("hotkeys.conf", on_hotkey, h);
    if (!g_fkeys_seen) {   /* a file from before: f1 / f2 brightness there was the old factory setting */
        if (h->b[HKA_BDOWN].kind == HKB_SINGLE && h->b[HKA_BDOWN].pin == CP_F1) h->b[HKA_BDOWN] = (ctrl_bind_t){HKB_OFF, -1};
        if (h->b[HKA_BUP].kind == HKB_SINGLE && h->b[HKA_BUP].pin == CP_F2) h->b[HKA_BUP] = (ctrl_bind_t){HKB_OFF, -1};
    }
}

static int bind_eq(const ctrl_bind_t *a, const ctrl_bind_t *b) {
    return a->kind == b->kind && (a->kind == HKB_OFF || a->pin == b->pin);
}

int ctrl_hotkeys_is_default(const ctrl_hotkeys_t *h) {
    ctrl_hotkeys_t d;
    ctrl_hotkeys_default(&d);
    if (h->modifier != d.modifier || h->quit_hold != d.quit_hold || h->bright_vol != d.bright_vol) return 0;
    for (int a = 0; a < HKA_COUNT; ++a) if (!bind_eq(&h->b[a], &d.b[a])) return 0;
    return 1;
}

int ctrl_hotkeys_save(const ctrl_hotkeys_t *h) {
    fsx_out_t o;
    FILE *f = open_write("hotkeys.conf", &o);
    if (!f) return -1;
    fprintf(f, "# PocketOS hotkeys (settings > buttons > shortcuts). mod = the modifier button\n");
    fprintf(f, "modifier=%s\nhold_quits=%s\n", ctrl_pin_name[h->modifier], h->quit_hold ? "on" : "off");
    fprintf(f, "brightness_menu_vol=%s\nfkeys=free\n", h->bright_vol ? "on" : "off");
    for (int a = 0; a < HKA_COUNT; ++a) {
        const ctrl_bind_t *b = &h->b[a];
        if (b->kind == HKB_OFF) fprintf(f, "%s=off\n", k_hk_key[a]);
        else fprintf(f, "%s=%s%s\n", k_hk_key[a], b->kind == HKB_CHORD ? "mod+" : "", ctrl_pin_name[b->pin]);
    }
    int r = fsx_commit(&o, 0);
    g_home_cached = -1;
    return r;
}

void ctrl_bind_text(const ctrl_hotkeys_t *h, const ctrl_bind_t *b, char *out, size_t cap) {
    if (b->kind == HKB_OFF) snprintf(out, cap, "off");
    else if (b->kind == HKB_SINGLE) snprintf(out, cap, "%s", ctrl_pin_show(b->pin));
    else snprintf(out, cap, "%s + %s", ctrl_pin_show(h->modifier), ctrl_pin_show(b->pin));
}

/* Built-in shortcuts (pocket-inputd hotkey.h): modifier + these while a game plays;
 * the three music ones on every screen. */
const char *ctrl_game_chord(int pin) {
    switch (pin) {
    case CP_B: return "Pause menu";       case CP_A: return "Reset";
    case CP_Y: return "Quick save";       case CP_X: return "Load last quick save";
    case CP_LEFT: return "Rewind";        case CP_RIGHT: return "Fast forward";
    case CP_START: return "Quit game";    case CP_L1: return "Screenshot";
    case CP_R1: return "Music play / pause everywhere";
    case CP_L2: return "Previous song everywhere";   case CP_R2: return "Next song everywhere";
    default: return NULL;
    }
}

const char *ctrl_hotkeys_conflict(const ctrl_hotkeys_t *h, char *msg, size_t cap) {
    char t[32];
    for (int a = 0; a < HKA_COUNT; ++a) {
        const ctrl_bind_t *b = &h->b[a];
        if (b->kind == HKB_OFF) continue;
        ctrl_bind_text(h, b, t, sizeof(t));
        if (b->pin == h->modifier) {
            snprintf(msg, cap, "%s uses %s, the modifier itself", ctrl_hk_label[a], t);
            return msg;
        }
        /* the same job (screenshot = mod + l1, play / pause = mod + r1) or ports only (quit = mod + start) may share */
        const char *gc = b->kind == HKB_CHORD ? ctrl_game_chord(b->pin) : NULL;
        if (gc && !(a == HKA_QUIT && b->pin == CP_START) && !(a == HKA_SHOT && b->pin == CP_L1) &&
            !(a == HKA_PLAY && b->pin == CP_R1)) {
            int music = b->pin == CP_R1 || b->pin == CP_L2 || b->pin == CP_R2;
            snprintf(msg, cap, "%s uses %s, which is %s%s", ctrl_hk_label[a], t, gc, music ? "" : " in games");
            return msg;
        }
        if (h->bright_vol && b->kind == HKB_CHORD && (b->pin == CP_VOLUP || b->pin == CP_VOLDN)) {
            snprintf(msg, cap, "%s uses %s, already %s + volume for brightness", ctrl_hk_label[a], t,
                     ctrl_pin_show(h->modifier));
            return msg;
        }
        for (int o = 0; o < a; ++o) {
            const ctrl_bind_t *c = &h->b[o];
            if (c->kind == HKB_OFF || c->pin != b->pin) continue;
            if (c->kind == b->kind || c->kind == HKB_SINGLE || b->kind == HKB_SINGLE) {
                snprintf(msg, cap, "%s and %s both use %s", ctrl_hk_label[o], ctrl_hk_label[a], t);
                return msg;
            }
        }
    }
    if (h->quit_hold && h->modifier != CP_MENU && h->modifier != CP_HOME) {
        snprintf(msg, cap, "Hold to quit needs menu or home as the modifier: games hold %s",
                 ctrl_pin_show(h->modifier));
        return msg;
    }
    return NULL;
}

int ctrl_modifier_next(int cur, int dir) {
    int i = 0;
    while (i < MOD_N && k_mods[i] != cur) ++i;
    return k_mods[((i % MOD_N) + dir + MOD_N) % MOD_N];
}

/* Cycle: off, f1, f2, home, mod + each other control (never the modifier). */
void ctrl_bind_step(const ctrl_hotkeys_t *h, ctrl_bind_t *b, int dir) {
    int n = 1 + 3 + CP_COUNT, cur = 0;
    if (b->kind == HKB_SINGLE) cur = b->pin == CP_F1 ? 1 : b->pin == CP_F2 ? 2 : 3;
    else if (b->kind == HKB_CHORD) cur = 4 + b->pin;
    for (int tries = 0; tries < n; ++tries) {
        cur = (cur + dir + n) % n;
        if (cur >= 4 && cur - 4 == h->modifier) continue;
        if (cur == 0) *b = (ctrl_bind_t){HKB_OFF, -1};
        else if (cur < 4) *b = (ctrl_bind_t){HKB_SINGLE, cur == 1 ? CP_F1 : cur == 2 ? CP_F2 : CP_HOME};
        else *b = (ctrl_bind_t){HKB_CHORD, cur - 4};
        return;
    }
}

int ctrl_home_is_hotkey(void) {
    if (g_home_cached < 0) {
        ctrl_hotkeys_t h;
        ctrl_hotkeys_load(&h);
        g_home_cached = h.modifier == CP_HOME;
        for (int a = 0; a < HKA_COUNT; ++a)
            if (h.b[a].kind == HKB_SINGLE && h.b[a].pin == CP_HOME) g_home_cached = 1;
    }
    return g_home_cached;
}

void ctrl_notify_inputd(void) {
    if (dev_snapshot_active() || !sys_hw_is_handheld()) return;
    int pid = 0;
    FILE *f = fopen("/var/run/pocket-inputd.pid", "r");
    if (f) { if (fscanf(f, "%d", &pid) != 1) pid = 0; fclose(f); }
    if (pid > 1 && kill((pid_t)pid, SIGHUP) != 0) fprintf(stderr, "[PocketOS] pocket-inputd: SIGHUP failed\n");
}
