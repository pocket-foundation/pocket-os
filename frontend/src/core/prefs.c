/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "core/prefs.h"
#include "core/companion.h"
#include "core/sfx.h"
#include "core/clock.h"
#include "core/fsx.h"
#include "core/later.h"
#include "core/light.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static sys_prefs_t g_cache;
static int         g_cached = 0;
static SDL_mutex  *g_mx;         /* the files; the cache is written by the main thread only */

static void prefs_path(char *out, size_t cap) {
    const char *override = getenv("POCKETOS_PREFS");   /* dev/test isolation (snapshot-ui.sh) */
    if (override && override[0]) { snprintf(out, cap, "%s", override); return; }
    const char *root = getenv("POCKET_FILES_ROOT");
    if (root && root[0] && access(root, W_OK) == 0) {
        char dir[512];
        snprintf(dir, sizeof(dir), "%.480s/.pocketos", root);
        mkdir(dir, 0755);
        snprintf(out, cap, "%.490s/settings.conf", dir);
    } else {
        snprintf(out, cap, "/tmp/pocketos-settings.conf");
    }
}

void prefs_dir(char *out, size_t cap) {
    char p[544];
    prefs_path(p, sizeof(p));
    char *sl = strrchr(p, '/');
    if (!sl) { if (cap) out[0] = '\0'; return; }
    *sl = '\0';
    snprintf(out, cap, "%s", p);
}

/* key, offset, default, min, max; values outside min..max load as the default
 * (so a hand-edited bad screen_off falls back to 30 s). */
typedef struct { const char *key; size_t off; int def, lo, hi; } pref_key_t;
#define K(name, field, d, lo, hi) {name, offsetof(sys_prefs_t, field), d, lo, hi}
static const pref_key_t KEYS[] = {
    K("theme", theme_idx, 0, 0, 99),
    K("brightness", brightness, 80, 10, 100),
    K("master_vol", master_vol, 80, 0, 150),
    /* game / music channels: 100 % = follow master (user decision 2026-12-12); the key was
     * renamed from "game_vol" (old default 40, never loaded back) so the old 40 is dropped */
    K("game_volume", game_vol, 100, 0, 100),
    K("music_volume", music_vol, 100, 0, 100),
    K("screen_off", screen_off_s, 30, 0, 300),
    K("vol_boost", vol_boost, 0, 0, 2),
    K("reader_serif", reader_serif, 1, 0, 1),
    K("reader_size", reader_size, 1, 0, 3),
    K("reader_paper", reader_paper, 0, 0, 1),
    K("video_resume", video_resume, 0, 0, 1),
    K("cpu_profile", cpu_profile, 0, 0, 2),
    K("bg_music", bg_music, 1, 0, 1),
    K("show_hidden", show_hidden, 0, 0, 1),
    K("sort_order", sort_order, 0, 0, 2),
    K("ui_sounds", ui_sounds, 1, 0, 2),
    K("time_auto", time_auto, 1, 0, 1),
    K("time_24h", time_24h, 1, 0, 1),
    K("time_zone", time_zone, 0, 0, CLOCK_TZ_COUNT - 1),
    K("game_resume", game_resume, 1, 0, 2),
    K("video_off", video_off, 0, 0, 1),
    K("lock_on_wake", lock_on_wake, 1, 0, 1),
    K("dnd", dnd, 0, 0, 1),
    K("led_template", led_template, 0, 0, 12),
    K("led_bright", led_bright, 0, 0, 2),
    K("led_effect", led_effect, 0, 0, 1),
    K("led_screenoff", led_screenoff, 0, 0, 2),
    K("led_lowbatt", led_lowbatt, 1, 0, 5),
    K("incognito", incognito, 0, 0, 1),
    K("wifi_ps", wifi_ps, 1, 0, 1),
    K("home_short", home_short, 0, 0, 3),
    K("home_long", home_long, 0, 0, 3),
    K("side_fn", side_fn, 0, 0, 6),
    K("side_invert", side_invert, 0, 0, 1),
    K("rewind_strip", game_rewind, 1, 0, 1),   /* new name on 2026-12-26: on for everyone; "game_rewind" was off by default */
    K("turbo_key", turbo_key, 0, 0, 2),
    K("game_ff_speed", game_ff_speed, 3, 2, 4),
    K("duo_seen", duo_seen, 0, 0, 15),
    K("duo_pen", duo_pen, 0, 0, 1),
    K("ui_mode", ui_mode, 0, 0, 0),   /* Console UI only (user decision 2026-12-27): a saved 1 (Modern) loads as 0 */
    K("ui_look", ui_look, 1, 0, 1),   /* not saved by 1.0.4 or older: its Console UI becomes the new one (user decision 2027-01-01) */
    K("ui_light", ui_light, 0, 0, 1),
    K("ui_text", ui_text, 0, 0, 2),
    K("ui_motion", ui_motion, 0, 0, 2),
    K("lock_wall", lock_wall, 0, 0, 120),
    K("wall_daily", wall_daily, 0, 0, 12),
    K("wall_day", wall_day, 0, 0, 99991231),
    K("wall_used1", wall_recent[0], 0, 0, 120),
    K("wall_used2", wall_recent[1], 0, 0, 120),
    K("wall_used3", wall_recent[2], 0, 0, 120),
    K("wall_used4", wall_recent[3], 0, 0, 120),
    K("wall_used5", wall_recent[4], 0, 0, 120),
    K("auto_update", auto_update, 1, 0, 2),
    K("swap_ab", swap_ab, 0, 0, 1),
    K("swap_moved", swap_moved, 0, 0, 1),
    K("port_buttons", port_buttons, 0, 0, 1),   /* read by pocket-port-run, not by the UI */
};
#define NKEYS ((int)(sizeof(KEYS) / sizeof(KEYS[0])))
static int *field(sys_prefs_t *p, int i) { return (int *)((char *)p + KEYS[i].off); }

static int screen_off_ok(int s) { return s == 0 || s == 15 || s == 30 || s == 60 || s == 120 || s == 300; }

/* The durable twin of settings.conf (see sys_hw_prefs_save). */
static void bak_path(const char *path, char *out, size_t cap) { snprintf(out, cap, "%s.bak", path); }

static int g_bak_ok;   /* the copy matches; a reload (reset, restore) makes the next save write it again */

static FILE *open_saved(const char *path) {
    struct stat st;
    g_bak_ok = 0;
    if (stat(path, &st) != 0) return NULL;   /* deleted = a reset (docs/system-maintenance.md): defaults, not the copy */
    if (st.st_size > 0) return fopen(path, "r");
    char b[560]; bak_path(path, b, sizeof(b));   /* emptied by a power cut */
    return fopen(b, "r");
}

void sys_hw_prefs_load(sys_prefs_t *out) {
    if (!out) return;
    later_flush();   /* a level that is still to be written */
    for (int i = 0; i < NKEYS; ++i) *field(out, i) = KEYS[i].def;
    out->passcode[0] = '\0';
    char path[544]; prefs_path(path, sizeof(path));
    FILE *fp = open_saved(path);
    if (fp) {
        char line[128];
        int light = -1;
        while (fgets(line, sizeof(line), fp)) {
            char *eq = strchr(line, '=');
            if (!eq) continue;
            *eq = '\0';
            if (strcmp(line, "passcode") == 0) {   /* salted hash only (core/lock.c) */
                char *v = eq + 1;
                v[strcspn(v, "\r\n")] = '\0';
                snprintf(out->passcode, sizeof(out->passcode), "%s", v);
                continue;
            }
            if (strcmp(line, "light") == 0) { light = atoi(eq + 1); continue; }
            for (int i = 0; i < NKEYS; ++i) {
                if (strcmp(line, KEYS[i].key) != 0) continue;
                char *end;
                long v = strtol(eq + 1, &end, 10);
                if (end != eq + 1) *field(out, i) = (int)v;
                break;
            }
        }
        fclose(fp);
        if (light > 0) out->brightness = light;
        else out->brightness = light_from_old(out->brightness);   /* saved by 1.0.2 or older */
    } else out->brightness = light_from_old(out->brightness);
    out->incognito = 0;   /* incognito is per session: always off at boot (user decision) */
    /* clamp (levels) or reset (choices) out-of-range values */
    if (out->brightness < LIGHT_MIN) out->brightness = LIGHT_MIN;
    if (out->brightness > 100) out->brightness = 100;
    if (out->master_vol < 0) out->master_vol = 0;
    if (out->master_vol > 150) out->master_vol = 150;
    if (out->game_vol < 0) out->game_vol = 0;
    if (out->game_vol > 100) out->game_vol = 100;
    if (out->music_vol < 0) out->music_vol = 0;
    if (out->music_vol > 100) out->music_vol = 100;
    for (int i = 4; i < NKEYS; ++i) {
        int *v = field(out, i);
        if (*v < KEYS[i].lo || *v > KEYS[i].hi) *v = KEYS[i].def;
    }
    if (!screen_off_ok(out->screen_off_s)) out->screen_off_s = 30;
    const char *um = getenv("POCKETOS_UI_MODE");   /* snapshots / tests: console | modern */
    if (um && um[0]) out->ui_mode = (strcmp(um, "modern") == 0);
    const char *lk = getenv("POCKETOS_UI_LOOK");   /* the same: classic | dots */
    if (lk && lk[0]) out->ui_look = (strcmp(lk, "dots") == 0);
    const char *lt = getenv("POCKETOS_UI_LIGHT");  /* 1 = light */
    if (lt && lt[0]) out->ui_light = lt[0] == '1';
    g_cache = *out;
    g_cached = 1;
    sfx_boot_mirror(out->ui_sounds, out->master_vol);
}

static int g_gone;   /* prefs_let_go(): the file is not ours any more */

static int write_conf(const char *path, int durable) {
    if (g_gone) return 0;
    fsx_out_t o;
    FILE *fp = fsx_begin(&o, path);
    if (!fp) return -1;
    for (int i = 0; i < NKEYS; ++i) fprintf(fp, "%s=%d\n", KEYS[i].key, i == 1 ? light_to_old(g_cache.brightness) : *field(&g_cache, i));
    fprintf(fp, "light=%d\n", g_cache.brightness);   /* the slider; "brightness" stays what an older system understands */
    if (g_cache.passcode[0]) fprintf(fp, "passcode=%s\n", g_cache.passcode);
    return fsx_commit(&o, durable);
}

static void write_soon(void) {   /* helper thread: whatever is the newest now */
    char path[544]; prefs_path(path, sizeof(path));
    SDL_LockMutex(g_mx);
    write_conf(path, 0);
    sfx_boot_mirror(g_cache.ui_sounds, g_cache.master_vol);
    SDL_UnlockMutex(g_mx);
}

static int same_choices(const sys_prefs_t *a, const sys_prefs_t *b) {   /* all but brightness and the volumes */
    int same = strcmp(a->passcode, b->passcode) == 0;
    for (int i = 0; same && i < NKEYS; ++i)
        if (i < 1 || i > 4) same = *field((sys_prefs_t *)a, i) == *field((sys_prefs_t *)b, i);
    return same;
}

/* The restart saves the settings like any other: after a reset or a restored backup that used to
 * bring the old ones back, and with them no welcome guide (2026-12-27). */
void prefs_let_go(int remove) {
    if (!g_mx) g_mx = SDL_CreateMutex();
    SDL_LockMutex(g_mx);
    g_gone = 1;
    char path[544], bak[560]; prefs_path(path, sizeof(path));
    bak_path(path, bak, sizeof(bak));
    if (remove) unlink(path);
    unlink(bak);
    SDL_UnlockMutex(g_mx);
}

int sys_hw_prefs_save_levels(const sys_prefs_t *in) {
    if (!in) return -1;
    if (!g_mx) g_mx = SDL_CreateMutex();
    if (!g_cached || !g_bak_ok || !same_choices(in, &g_cache)) return sys_hw_prefs_save(in);
    g_cache = *in;
    later_run(write_soon, 700);   /* a held key: once, after the last step */
    return 0;
}

/* Brightness and the volumes (KEYS[1..4]) change with every held-key step:
 * those saves skip the slow fsync. Any other change also writes the fsynced
 * copy that load falls back to. */
int sys_hw_prefs_save(const sys_prefs_t *in) {
    if (!in) return -1;
    sys_prefs_t next = *in;
    int same = g_cached && same_choices(&next, &g_cache);
    if (g_mx) SDL_LockMutex(g_mx);
    g_cache = next;
    g_cached = 1;
    char path[544], bak[560]; prefs_path(path, sizeof(path));
    bak_path(path, bak, sizeof(bak));
    int rc = write_conf(path, 0);
    if (!same || !g_bak_ok) {
        g_bak_ok = write_conf(bak, 1) == 0;
        if (!g_bak_ok) rc = -1;
    }
    sfx_boot_mirror(g_cache.ui_sounds, g_cache.master_vol);
    if (g_mx) SDL_UnlockMutex(g_mx);
    companion_tell();   /* incognito */
    return rc;
}

const sys_prefs_t *prefs_get(void) {
    if (!g_cached) { sys_prefs_t p; sys_hw_prefs_load(&p); }
    return &g_cache;
}

int prefs_hide_entry(const char *dir, const char *name, int is_dir) {
    if (!name || !name[0]) return 1;
    if (!strcmp(name, ".") || !strcmp(name, "..")) return 1;
    if (prefs_get()->show_hidden) return 0;
    if (name[0] == '.') return 1;
    char p[1024];
    if (snprintf(p, sizeof(p), "%s/%s", dir ? dir : ".", name) >= (int)sizeof(p)) return 0;
    if (is_dir < 0) {
        struct stat st;
        is_dir = (stat(p, &st) == 0 && S_ISDIR(st.st_mode));
    }
    if (!is_dir) return 0;
    size_t n = strlen(p);
    if (n + 9 >= sizeof(p)) return 0;
    memcpy(p + n, "/.hidden", 9);
    return access(p, F_OK) == 0;
}

int prefs_reader_px(int size_idx) {
    static const int px[4] = {26, 30, 34, 38};
    return px[(size_idx >= 0 && size_idx < 4) ? size_idx : 1];
}
