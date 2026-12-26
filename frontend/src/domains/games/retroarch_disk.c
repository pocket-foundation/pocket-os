/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/retroarch_disk.h"
#include "domains/games/retroarch_abi.h"
#include "core/dev_mode.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct retro_disk_control_ext_callback g_cb;
static int  g_have, g_ext;
static char g_rec[640], g_rec_old[640];

void ra_disk_reset(void) { memset(&g_cb, 0, sizeof(g_cb)); g_have = g_ext = 0; g_rec[0] = g_rec_old[0] = '\0'; }

int ra_disk_env(unsigned cmd, void *data) {
    if (cmd == RETRO_ENVIRONMENT_GET_DISK_CONTROL_INTERFACE_VERSION) { if (data) *(unsigned *)data = 1; return 1; }
    if (cmd != RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE && cmd != RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE) return -1;
    if (!data) return 0;
    memset(&g_cb, 0, sizeof(g_cb));
    g_ext = cmd == RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE;
    /* the old struct is the first seven pointers of the ext one */
    memcpy(&g_cb, data, g_ext ? sizeof(g_cb) : offsetof(struct retro_disk_control_ext_callback, set_initial_image));
    g_have = g_cb.get_num_images && g_cb.get_image_index && g_cb.set_image_index;
    return 1;
}

/* {"image_index": 1, "image_path": "/mnt/SD1/roms/psx/Game (Disc 2).chd"} */
static int rec_read(unsigned *idx, char *path, size_t cap) {
    FILE *f = g_rec[0] ? fopen(g_rec, "r") : NULL;
    if (!f && g_rec_old[0]) f = fopen(g_rec_old, "r");
    if (!f) return 0;
    char b[1400];
    b[fread(b, 1, sizeof(b) - 1, f)] = '\0';
    fclose(f);
    const char *i = strstr(b, "\"image_index\""), *p = strstr(b, "\"image_path\"");
    if (!i || !(i = strchr(i + 13, ':'))) return 0;
    *idx = (unsigned)strtoul(i + 1, NULL, 10);
    path[0] = '\0';
    if (p && (p = strchr(p + 12, ':')) && (p = strchr(p, '"'))) {
        size_t n = 0;
        for (++p; *p && *p != '"' && n + 1 < cap; ++p) path[n++] = (*p == '\\' && p[1]) ? *++p : *p;
        path[n] = '\0';
    }
    return 1;
}

static void rec_write(unsigned idx) {
    if (!g_rec[0] || (dev_snapshot_active() && !getenv("POCKETOS_SNAPSHOT_STATES"))) return;   /* like games_state.c */
    char path[1024] = "";
    if (g_ext && g_cb.get_image_path && !g_cb.get_image_path(idx, path, sizeof(path))) path[0] = '\0';
    FILE *f = fopen(g_rec, "w");
    if (!f) return;
    fprintf(f, "{\n  \"image_index\": %u,\n  \"image_path\": \"", idx);
    for (const char *c = path; *c; ++c) { if (*c == '"' || *c == '\\') fputc('\\', f); fputc(*c, f); }
    fputs("\"\n}\n", f);
    fclose(f);
}

void ra_disk_begin(const char *dir, const char *old_dir, const char *rom_stem) {
    snprintf(g_rec, sizeof(g_rec), "%.320s/%.200s.ldci", dir, rom_stem);
    snprintf(g_rec_old, sizeof(g_rec_old), "%.320s/%.200s.ldci", old_dir, rom_stem);
    unsigned idx;
    char path[1024];
    if (g_have && g_ext && g_cb.set_initial_image && rec_read(&idx, path, sizeof(path)) && idx > 0)
        g_cb.set_initial_image(idx, path);   /* the core checks the path against its playlist at load */
}

int ra_disk_count(void) { return g_have ? (int)g_cb.get_num_images() : 0; }
int ra_disk_index(void) { return g_have ? (int)g_cb.get_image_index() : 0; }

void ra_disk_label(int idx, char *out, size_t cap) {
    out[0] = '\0';
    if (!g_have || idx < 0 || cap < 2) return;
    if (g_ext && g_cb.get_image_label && g_cb.get_image_label((unsigned)idx, out, cap) && out[0]) return;
    char p[1024];
    out[0] = '\0';
    if (!g_ext || !g_cb.get_image_path || !g_cb.get_image_path((unsigned)idx, p, sizeof(p))) return;
    const char *sl = strrchr(p, '/'), *nm = sl ? sl + 1 : p, *dot = strrchr(nm, '.');
    snprintf(out, cap, "%.*s", (int)(dot && dot != nm ? dot - nm : (long)strlen(nm)), nm);
}

/* Libretro's swap: open the tray, pick the disc, close the tray. A core that
 * already reports the tray open is not opened again; the tray is always closed
 * afterwards, even when the core refuses the disc, so the game never sits on an
 * open drive. */
int ra_disk_insert(int idx) {
    if (!g_have || idx < 0 || idx >= ra_disk_count()) return -1;
    if (idx == ra_disk_index()) return 0;
    int was_open = g_cb.get_eject_state ? g_cb.get_eject_state() : 0;
    if (!was_open && g_cb.set_eject_state && !g_cb.set_eject_state(true)) return -1;
    int ok = g_cb.set_image_index((unsigned)idx);
    if (g_cb.set_eject_state) g_cb.set_eject_state(false);
    if (!ok) return -1;
    rec_write((unsigned)idx);
    return 0;
}
