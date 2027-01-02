/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Core options and what PocketOS sets for a core (retroarch_opt.h). */
#include "domains/games/retroarch_opt.h"
#include "domains/games/retroarch.h"
#include "domains/games/retroarch_abi.h"
#include "domains/games/retroarch_fx.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define CORE_DATA "/usr/share/pocketos/cores"   /* PPSSPP/ (os/package/libretro-ppsspp) */

static ra_core_opt_t g_opt[RA_MAX_OPTS];
static int           g_cnt, g_dirty;
static char          g_core[80];

/* Our defaults, for this chip and screen ("reset to default" comes back to them). */
static const struct { const char *key, *val; } OWN[] = {
    {"ppsspp_texture_anisotropic_filtering", "disabled"},   /* costs the GE8300 a lot, shows nothing at 480 x 272 */
    {"ppsspp_inflight_frames", "Up to 1"},                  /* one frame less delay on the buttons */
    {"ppsspp_frameskip", "1"},                              /* heavy scenes: the game keeps its speed, single frames */
    {"ppsspp_auto_frameskip", "enabled"},                   /* are not drawn while it is late */
    {"ppsspp_texture_mipmaps", "enabled"},                  /* the GE8300 has little memory bandwidth (ours, in the package) */
    {"ppsspp_analog_is_circular", "enabled"},               /* our stick gives a circle (0.7 / 0.7 at a full diagonal), */
                                                            /* games expect a square and would walk, not run */
    {"mupen64plus-43screensize", "512x384"},                /* half the screen, patch 0012; nearly as fast as 320x240, 640x480 is not */
    {"mupen64plus-ThreadedRenderer", "True"},               /* the drawing gets a CPU core of its own */
    {"mupen64plus-MaxTxCacheSize", "1500"},                 /* the default is most of our memory */
    {"mupen64plus-EnableCopyColorToRDRAM", "Off"},          /* each picture back to the console's memory: more than half of */
    {"mupen64plus-EnableCopyDepthToRDRAM", "Off"},          /* the time. The core's own list turns it on for games that need it */
    {"fbneo-hiscores", "disabled"},                         /* they would sit in the save states with addresses of this run */
    {"reicast_per_content_vmus", "VMU A1"},                 /* a memory card per game, with the other saves */
    {"reicast_anisotropic_filtering", "off"},               /* like the psp one */
    {"melonds_opengl_resolution", "1"},                     /* the GPU draws it, ours (patch 0002); "High" on the Display page: 2 */
    {"melonds_console_mode", "ds"},                         /* DSi mode needs files of a real one */
    {"melonds_sysfile_mode", "builtin"},                    /* the free BIOS inside the core: nothing to look for */
    {"melonds_show_cursor", "disabled"},                    /* the pen is ours (retroarch_duo.h) */
    {"melonds_boot_mode", "direct"},                        /* straight into the game: the free firmware has no menu */
    {"melonds_homebrew_sdcard", "disabled"}, {"melonds_dsi_sdcard", "disabled"},
    {"melonds_show_unsupported_features", "disabled"}, {"melonds_show_bios_warnings", "disabled"},   /* its notes on the picture */
    {"melonds_show_current_layout", "disabled"}, {"melonds_show_mic_state", "disabled"},
    {"melonds_show_camera_state", "disabled"}, {"melonds_show_sensor_reading", "disabled"}, {"melonds_show_lid_state", "disabled"},
    {"melonds_network_mode", "disabled"},                   /* the DS's Wi-Fi: no use for it here */
    {"melonds_touch_mode", "touch"},                        /* the place comes from us */
    {"melonds_mic_input", "blow"},                          /* no microphone: L3 blows into it */
    {"melonds_number_of_screen_layouts", "1"},              /* always both, one below the other: we show one of them large */
    {"reicast_analog_stick_deadzone", "0%"},                /* pocket-inputd has one */
};

/* Not offered: what cannot work here (other graphics systems, network play). The core keeps its own default. */
static int hidden(const char *key) {
    static const char *const no[] = {
        "ppsspp_backend", "ppsspp_software_rendering", "ppsspp_mulitsample_level", "ppsspp_texture_shader", "ppsspp_vr_mode",
        "ppsspp_enable_wlan", "ppsspp_change_", "ppsspp_wlan_", "ppsspp_enable_builtin_", "ppsspp_pro_ad_hoc_", "ppsspp_enable_upnp",
        "ppsspp_upnp_", "ppsspp_port_offset", "ppsspp_minimum_timeout", "ppsspp_forced_first_connect", "ppsspp_memstick_inserted",
        "mupen64plus-parallel-rdp-", "mupen64plus-angrylion-", "mupen64plus-rdp-plugin", "mupen64plus-169screensize", "mupen64plus-Overscan",
        "mupen64plus-EnableOverscan", "mupen64plus-txHires", "mupen64plus-EnableHiRes", "mupen64plus-EnableEnhancedHighRes", "mupen64plus-MaxHiRes",
        "mupen64plus-txCache", "mupen64plus-pak2", "mupen64plus-pak3", "mupen64plus-pak4", "mupen64plus-astick-deadzone", "mupen64plus-EnableShadersStorage",
        "mupen64plus-EnableTextureCache", "mupen64plus-GLideN64Ini", "mupen64plus-IgnoreTLB", "mupen64plus-Dithering", "mupen64plus-RDRAMImage",
        "reicast_emulate_bba", "reicast_upnp", "reicast_dcnet", "reicast_network_output", "reicast_oit_", "reicast_lightgun", "reicast_show_",
        "reicast_vmu1_", "reicast_vmu2_", "reicast_vmu3_", "reicast_vmu4_", "reicast_device_port", "reicast_linked_vmu", "reicast_dump_",
        "reicast_force_freeplay", "reicast_coin_limit", "reicast_screen_rotation", "reicast_texupscale",
        "melonds_console_mode", "melonds_sysfile_", "melonds_boot_mode", "melonds_dsi_", "melonds_firmware_nds", "melonds_firmware_dsi", "melonds_firmware_wfc", "melonds_firmware_alarm",
        "melonds_firmware_enable_alarm", "melonds_network_", "melonds_direct_network", "melonds_mac_", "melonds_touch_mode", "melonds_render_mode", "melonds_opengl_",
        "melonds_compute_", "melonds_homebrew_", "melonds_start_time_", "melonds_sync_time", "melonds_solar_", "melonds_show_", "melonds_battery_", "melonds_ds_battery",
        "melonds_rumble_", "melonds_number_of_screen", "melonds_screen_", "melonds_hybrid_", "melonds_joystick_", "melonds_cursor_timeout",
        "yabasanshiro_force_hle_bios", "yabasanshiro_multitap_", "yabasanshiro_sh2coretype", "yabasanshiro_resolution_mode", "yabasanshiro_rbg_",
    };
    for (size_t i = 0; i < sizeof(no) / sizeof(no[0]); ++i) if (!strncmp(key, no[i], strlen(no[i]))) return 1;
    return 0;
}

static void own_default(ra_core_opt_t *o) {
    for (size_t i = 0; i < sizeof(OWN) / sizeof(OWN[0]); ++i)
        for (int v = 0; !strcmp(o->key, OWN[i].key) && v < o->val_cnt; ++v)
            if (!strcmp(o->vals[v], OWN[i].val)) o->cur = o->def = v;
    const char *dev = getenv("POCKETOS_CORE_OPTS");   /* "key=value,key=value": scripts/bench-game.sh compares them */
    for (int v = 0; dev && v < o->val_cnt; ++v) {
        char kv[140];
        snprintf(kv, sizeof(kv), "%s=%s,", o->key, o->vals[v]);
        if (strstr(dev, kv)) o->cur = v;
    }
}

void ra_opt_begin(const char *core_so) {
    g_cnt = g_dirty = 0;
    snprintf(g_core, sizeof(g_core), "%.79s", core_so ? core_so : "");
}
void ra_opt_touch(void) { g_dirty = 1; }
const char *ra_opt_core(void) { return g_core; }

const char *ra_opt_system_dir(const char *bios_dir) {
    char own[320];
    snprintf(own, sizeof(own), "%.280s/PPSSPP/compat.ini", bios_dir);
    return !strncmp(g_core, "ppsspp", 6) && access(own, R_OK) != 0 ? CORE_DATA : bios_dir;
}

static void parse_variables(const struct retro_variable *vars) {
    if (!vars) return;
    g_cnt = 0;
    for (int i = 0; vars[i].key && vars[i].value && g_cnt < RA_MAX_OPTS; ++i) {
        ra_core_opt_t *o = &g_opt[g_cnt];
        if (hidden(vars[i].key)) continue;
        memset(o, 0, sizeof(*o));
        snprintf(o->key, sizeof(o->key), "%.63s", vars[i].key);
        const char *semi = strchr(vars[i].value, ';');
        if (!semi) continue;
        size_t llen = (size_t)(semi - vars[i].value);
        if (llen >= sizeof(o->label)) llen = sizeof(o->label) - 1;
        memcpy(o->label, vars[i].value, llen); o->label[llen] = '\0';
        const char *p = semi + 1;
        while (*p == ' ') p++;
        while (*p && o->val_cnt < RA_MAX_OPT_VALS) {
            const char *bar = strchr(p, '|');
            size_t vl = bar ? (size_t)(bar - p) : strlen(p);
            if (vl >= sizeof(o->vals[0])) vl = sizeof(o->vals[0]) - 1;
            memcpy(o->vals[o->val_cnt], p, vl); o->vals[o->val_cnt][vl] = '\0';
            o->val_cnt++;
            if (!bar) break;
            p = bar + 1;
        }
        if (o->val_cnt > 0) { own_default(o); g_cnt++; }
    }
}

static bool no_waits(unsigned cmd, void *data) { (void)cmd; (void)data; return true; }   /* nothing of ours keeps a core waiting */

int ra_opt_env(unsigned cmd, void *data) {
    if (cmd == RETRO_ENVIRONMENT_GET_CLEAR_ALL_THREAD_WAITS_CB) { if (data) *(retro_environment_t *)data = no_waits; return data != NULL; }
    if (cmd == RETRO_ENVIRONMENT_SET_VARIABLES)       { parse_variables(data); return 1; }
    if (cmd == RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE) { if (data) { *(bool *)data = g_dirty != 0; g_dirty = 0; } return 1; }
    if (cmd != RETRO_ENVIRONMENT_GET_VARIABLE || !data) return -1;
    struct retro_variable *v = data;
    v->value = NULL;
    for (int i = 0; i < g_cnt; ++i) {
        if (!v->key || strcmp(g_opt[i].key, v->key) != 0) continue;
        const char *look = g_opt[i].cur == g_opt[i].def ? ra_fx_core_opt(v->key) : NULL;
        v->value = look ? look : g_opt[i].vals[g_opt[i].cur];
        return 1;
    }
    if (v->key && !strcmp(v->key, "mupen64plus-EnableShadersStorage")) { v->value = "True"; return 1; }   /* not offered, but not off */
    for (size_t i = 0; v->key && i < sizeof(OWN) / sizeof(OWN[0]); ++i)
        if (!strcmp(v->key, OWN[i].key)) { const char *look = ra_fx_core_opt(v->key); v->value = look ? look : OWN[i].val; return 1; }   /* one we don't show: ours all the same */
    return 0;
}

int retroarch_opt_count(void) { return g_cnt; }
const ra_core_opt_t *retroarch_opt_get(int idx) { return (idx >= 0 && idx < g_cnt) ? &g_opt[idx] : NULL; }
void retroarch_opt_step(int idx, int delta) {
    if (idx < 0 || idx >= g_cnt || g_opt[idx].val_cnt <= 1) return;
    g_opt[idx].cur = (g_opt[idx].cur + delta + g_opt[idx].val_cnt) % g_opt[idx].val_cnt;
    g_dirty = 1;
}
void retroarch_opt_reset_defaults(void) {
    for (int i = 0; i < g_cnt; ++i) g_opt[i].cur = g_opt[i].def;
    g_dirty = 1;
}

/* The core's file: a dev folder, the user's own, the system's, then the card. */
int ra_core_find(const char *core_so, char *out, size_t cap) {
    if (!core_so || !core_so[0]) return 0;
    const char *env = getenv("POCKET_LIBRETRO_CORES"), *home = getenv("HOME");
    char p[512];
    if (env && env[0]) { snprintf(p, sizeof(p), "%.420s/%.80s", env, core_so); if (access(p, R_OK) == 0) { snprintf(out, cap, "%s", p); return 1; } }
    if (home && home[0]) { snprintf(p, sizeof(p), "%.380s/.config/retroarch/cores/%.80s", home, core_so); if (access(p, R_OK) == 0) { snprintf(out, cap, "%s", p); return 1; } }
    static const char *const dirs[] = {"/usr/lib/libretro", "/usr/lib/aarch64-linux-gnu/libretro", "/usr/lib/x86_64-linux-gnu/libretro", "/usr/share/libretro/cores", "/mnt/SD1/cores"};
    for (size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); ++i) {
        snprintf(p, sizeof(p), "%s/%.80s", dirs[i], core_so);
        if (access(p, R_OK) == 0) { snprintf(out, cap, "%s", p); return 1; }
    }
    return 0;
}
