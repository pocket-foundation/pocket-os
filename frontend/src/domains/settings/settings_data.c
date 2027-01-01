/* SPDX-License-Identifier: AGPL-3.0-only */
/* What the settings rows do: live values, the words at the right, change, open,
 * and the way back to the factory value. The table is in settings_rows.c. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_priv.h"
#include "domains/settings/settings_net.h"
#include "domains/settings/settings_usb.h"
#include "domains/settings/settings_ctrl.h"
#include "domains/settings/settings_sys.h"
#include "domains/media/media_session.h"
#include "core/art_job.h"
#include "core/leds.h"
#include "core/lock.h"
#include "core/prefs.h"
#include "core/recents.h"
#include "core/sys_hw.h"
#include "core/ui.h"
#include "core/wallpaper.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static char g_ota_slot[32] = "Slot a";

/* ---------------- values ---------------- */

/* The volumes belong to the mixer; everything else keeps its value in the row. */
static int value_now(const setting_item_t *it) {
    if (it->id == SID_VOLUME) return media_mixer_get()->master_vol;
    if (it->id == SID_GAME_VOL) return media_mixer_get()->game_vol;
    return it->value;
}

static void sync_row(setting_item_t *it) {
    if (set_pref_has(it->id)) it->value = set_pref_index(it->id);
    else if (it->id == SID_BRIGHTNESS) it->value = sys_hw_get_brightness();
    else if (it->id == SID_REPEAT) it->value = (int)media_prefs_get()->repeat;
    else if (it->id == SID_SSH) it->value = settings_net_ssh_enabled();
    else it->value = value_now(it);
}

int set_level_max(const setting_item_t *it) { return it->id == SID_VOLUME ? media_mixer_get()->max_vol : 100; }

/* "text size" only sizes console; the clock can only be asked for over wi-fi. */
int set_is_inert(const setting_item_t *it) {
    return (it->id == SID_TEXT_SIZE && !ui_console()) || (it->id == SID_TIME_SYNC && !set_time_can_sync());
}

const char *set_help(const setting_item_t *it) {
    static char buf[160];
    const char *h = set_time_help(it);
    if (h || (h = set_side_help(it))) return h;
    if (it->id == SID_WALLPAPER && (!ui_console() || ui_dots())) return "The picture behind the lock screen: one of ours, or a photo of yours.";
    if (it->id == SID_USB) {
        const usb_debug_status_t *u = settings_usb_status();
        if (u->state != USB_ST_ERROR || !u->error[0]) return it->help;
        snprintf(buf, sizeof(buf), "%.88s %.64s", u->error, u->hint[0] ? u->hint : "");
        return buf;
    }
    if (it->id != SID_SSH || !it->value) return it->help;
    const char *ip = settings_net_address();
    if (!ip[0]) return "On, but it needs Wi-Fi. Connect first.";
    snprintf(buf, sizeof(buf), "On a computer, type: ssh root@%s and the password %.64s", ip, settings_net_ssh_pass());
    return buf;
}

/* ---------------- system slot and version ---------------- */

static const char *ota_bin(void) {
    if (access("/usr/libexec/pocketos/pocket-update", X_OK) == 0) return "/usr/libexec/pocketos/pocket-update";
    if (access("os/board/common/rootfs-overlay/usr/libexec/pocketos/pocket-update", X_OK) == 0)
        return "os/board/common/rootfs-overlay/usr/libexec/pocketos/pocket-update";
    return NULL;
}

static SDL_mutex *g_ota_mu;
static volatile int g_ota_busy;

/* Reads /etc/pocketos/version (same file pocket-update reports); POCKETOS_VERSION_FALLBACK otherwise. */
static const char *version_str(void) {
    static char ver[24];
    if (!ver[0]) {
        FILE *fp = fopen("/etc/pocketos/version", "r");
        if (fp) { if (fgets(ver, sizeof(ver), fp)) ver[strcspn(ver, "\r\n")] = '\0'; fclose(fp); }
        if (!ver[0]) snprintf(ver, sizeof(ver), "%s", POCKETOS_VERSION_FALLBACK);
    }
    return ver;
}

static int ota_status_thread(void *arg) {
    (void)arg;
    const char *bin = ota_bin();
    char cmd[256], line[128], run[8] = "a", def[8] = "a", slot[32];
    snprintf(cmd, sizeof(cmd), "%s status 2>/dev/null", bin);
    FILE *fp = popen(cmd, "r");
    if (fp) {
        while (fgets(line, sizeof(line), fp)) {
            line[strcspn(line, "\r\n")] = '\0';
            if (strncmp(line, "running=", 8) == 0) snprintf(run, sizeof(run), "%.4s", line + 8);
            else if (strncmp(line, "default=", 8) == 0) snprintf(def, sizeof(def), "%.4s", line + 8);
        }
        pclose(fp);
        if (strcmp(run, def) == 0) snprintf(slot, sizeof(slot), "Slot %s", (run[0] == 'b') ? "B" : "A");
        else snprintf(slot, sizeof(slot), "%s -> %s", (run[0] == 'b') ? "B" : "A", (def[0] == 'b') ? "B" : "A");
        SDL_LockMutex(g_ota_mu);
        snprintf(g_ota_slot, sizeof(g_ota_slot), "%s", slot);
        SDL_UnlockMutex(g_ota_mu);
    }
    g_ota_busy = 0;
    return 0;
}

/* Non-blocking: slot status comes from a worker thread. */
static void ota_refresh_status(void) {
    if (!ota_bin() || g_ota_busy) return;
    if (!g_ota_mu) g_ota_mu = SDL_CreateMutex();
    g_ota_busy = 1;
    SDL_Thread *t = SDL_CreateThread(ota_status_thread, "ota-status", NULL);
    if (t) SDL_DetachThread(t); else g_ota_busy = 0;
}

void settings_build_info(char *out, size_t cap) {
    char slot[32];
    if (g_ota_mu) SDL_LockMutex(g_ota_mu);
    snprintf(slot, sizeof(slot), "%s", g_ota_slot);
    if (g_ota_mu) SDL_UnlockMutex(g_ota_mu);
    snprintf(out, cap, "%s \xC2\xB7 %s", version_str(), slot);
}

/* ---------------- words ---------------- */

static int sys_page(set_id_t id) {
    switch (id) {
    case SID_UPDATES:       return SYS_UPDATES;
    case SID_PREVIOUS:      return SYS_PREVIOUS;
    case SID_STORAGE:       return SYS_STORAGE;
    case SID_BACKUP:        return SYS_BACKUP;
    case SID_RESET:         return SYS_RESET;
    case SID_ABOUT:         return SYS_ABOUT;
    case SID_ACHV:          return SYS_ACHV;
    case SID_CLEAR_HISTORY: return SYS_HISTORY;
    default:                return SYS_NONE;
    }
}

static int ctrl_page(set_id_t id) {
    return id == SID_STICKS ? CTRL_STICKS : id == SID_REMAP ? CTRL_REMAP : id == SID_HOTKEYS ? CTRL_HOTKEYS :
           id == SID_CHECK ? CTRL_CHECK : id == SID_LIGHTS ? CTRL_LIGHTS : id == SID_WALLPAPER ? CTRL_WALL : CTRL_NONE;
}

static void words_of(const setting_item_t *it, int v, char *out, size_t cap) {
    if (it->kind == KIND_TOGGLE) snprintf(out, cap, "%s", v ? "On" : "Off");
    else if (it->kind == KIND_LEVEL) snprintf(out, cap, "%d", v);
    else if (it->id == SID_LIGHTS) snprintf(out, cap, "%s", leds_template(v)->name);
    else if (it->nopt > 0) snprintf(out, cap, "%s", it->opts[v >= 0 && v < it->nopt ? v : 0].label);
    else out[0] = '\0';
}

void set_format(const setting_item_t *it, char *out, size_t cap) {
    if (it->id == SID_TEXT_SIZE && set_is_inert(it)) { snprintf(out, cap, "Console only"); return; }
    if (set_time_format(it, out, cap)) return;
    const char *s = NULL;
    switch (it->id) {
    case SID_WALLPAPER: s = wall_label(); break;
    case SID_WIFI:      s = settings_net_wifi_summary(); break;
    case SID_BT:        s = settings_net_bt_summary(); break;
    case SID_SSH_USER:  s = "root"; break;
    case SID_SSH_PASS:  s = settings_net_ssh_pass()[0] ? settings_net_ssh_pass() : "Made at first use"; break;
    case SID_USB:       s = settings_usb_summary(); break;
    case SID_ADDRESS:   s = settings_net_address()[0] ? settings_net_address() : "Not connected"; break;
    case SID_PASSCODE:  s = lock_pin_is_set() ? "Set" : "None"; break;
    case SID_GAME_ART:  art_job_value(out, cap); return;
    case SID_ABOUT:     s = version_str(); break;
    case SID_ACHV:      s = acc_summary(); break;
    case SID_RESET: case SID_CHECK: s = ""; break;
    case SID_STICKS: case SID_REMAP: case SID_HOTKEYS: s = settings_ctrl_summary(ctrl_page(it->id)); break;
    default: if (sys_page(it->id) != SYS_NONE) s = settings_sys_summary(sys_page(it->id)); break;
    }
    if (s) snprintf(out, cap, "%s", s);
    else words_of(it, value_now(it), out, cap);
}

/* ---------------- change ---------------- */

static void pick_level(setting_item_t *it, int v) {
    int max = set_level_max(it), min = it->id == SID_BRIGHTNESS ? 10 : 0;
    v = v < min ? min : v > max ? max : v;
    sys_prefs_t p = *prefs_get();
    if (it->id == SID_BRIGHTNESS) {
        sys_hw_set_brightness(v);
        p.brightness = v;
    } else {
        media_mixer_adjust(it->id == SID_VOLUME ? 0 : 2, v - value_now(it));
        if (it->id == SID_VOLUME) sys_hw_set_volume(media_mixer_get()->master_vol);
        p.master_vol = media_mixer_get()->master_vol;
        p.game_vol = media_mixer_get()->game_vol;
    }
    sys_hw_prefs_save(&p);
    it->value = v;
}

void set_pick(app_ctx_t *ctx, setting_item_t *it, int v) {
    if (it->kind == KIND_LEVEL) { pick_level(it, v); return; }
    if (it->id == SID_SSH) { it->value = settings_net_ssh_set(ctx, v); return; }
    if (it->id == SID_REPEAT) {   /* media owns it and only steps forward */
        for (int i = 0; i < REPEAT_COUNT && (int)media_prefs_get()->repeat != v; ++i) media_repeat_cycle();
        it->value = (int)media_prefs_get()->repeat;
        return;
    }
    if (!set_pref_has(it->id)) return;
    set_pref_store(it->id, v);
    it->value = set_pref_index(it->id);
}

static void open_page(app_ctx_t *ctx, setting_item_t *it) {
    if (set_is_inert(it) || set_time_open(ctx, it)) return;
    if (it->id == SID_CLEAR_HISTORY) {   /* an empty history needs no confirm */
        int n = 0;
        recents_list(&n);
        if (n == 0) { shell_toast(ctx, "Nothing to clear", 0); return; }
    }
    if (it->id == SID_WIFI) settings_net_open_wifi(ctx);
    else if (it->id == SID_BT) settings_net_open_bt(ctx);
    else if (it->id == SID_SSH_PASS) settings_ssh_pass_open();
    else if (it->id == SID_USB) settings_usb_open(ctx);
    else if (it->id == SID_GAME_ART) shell_push(ctx, DOMAIN_COVERS);
    else if (it->id == SID_PASSCODE) lock_pin_setup_request();   /* the shell's pad: set, or the current one first, then change / remove */
    else if (ctrl_page(it->id) != CTRL_NONE) settings_ctrl_open(ctrl_page(it->id));
    else if (sys_page(it->id) != SYS_NONE) settings_sys_open(ctx, sys_page(it->id));
}

void set_press(app_ctx_t *ctx, setting_item_t *it) {
    if (it->kind == KIND_TOGGLE) set_pick(ctx, it, !it->value);
    else if (it->kind == KIND_PAGE) open_page(ctx, it);
}

void set_step(app_ctx_t *ctx, setting_item_t *it, int dir) {
    if (set_is_inert(it) || it->kind == KIND_INFO) return;
    if (it->kind == KIND_PAGE) { if (dir > 0) open_page(ctx, it); return; }
    if (it->kind == KIND_LEVEL) { set_pick(ctx, it, value_now(it) + dir * (it->id == SID_VOLUME ? 5 : 10)); return; }
    int to = it->value + dir, n = it->kind == KIND_TOGGLE ? 2 : it->nopt;
    if (to >= 0 && to < n) set_pick(ctx, it, to);   /* stops at the ends */
}

/* ---------------- factory ---------------- */

int set_changed(const setting_item_t *it) {
    if (it->id == SID_WALLPAPER) return strcmp(wall_label(), wall_name(WALL_NONE)) != 0;
    if (it->id == SID_USB) return settings_usb_state_code() != 0;
    if (it->factory == FAC_PAGE) return settings_ctrl_changed(ctrl_page(it->id));
    return it->factory >= 0 && value_now(it) != it->factory && !set_is_inert(it) && set_row_shown(it);
}

int set_can_reset(const setting_item_t *it) { return set_changed(it) && (it->factory >= 0 || it->id == SID_WALLPAPER); }

void set_factory_word(const setting_item_t *it, char *out, size_t cap) {
    if (it->id == SID_WALLPAPER) snprintf(out, cap, "%s", wall_name(WALL_NONE));
    else if (it->factory >= 0) words_of(it, it->factory, out, cap);
    else out[0] = '\0';
}

void set_to_factory(app_ctx_t *ctx, setting_item_t *it) {
    if (!set_can_reset(it)) return;
    char w[48], msg[64];
    if (it->id == SID_WALLPAPER) wall_use(WALL_NONE);
    else set_pick(ctx, it, it->factory);
    if (it->id == SID_SSH) return;   /* says so itself */
    set_factory_word(it, w, sizeof(w));
    snprintf(msg, sizeof(msg), "Back to: %s", w);
    shell_toast(ctx, msg, 0);
}

int set_changed_in(int cat) {
    int n = 0;
    for (int i = 0; i < set_row_count(); ++i) {
        const setting_item_t *it = set_row_at(i);
        if (cat < 0 || it->cat == cat) n += set_changed(it);
    }
    return n;
}

void set_sync(void) {
    for (int i = 0; i < set_row_count(); ++i) sync_row(set_row_at(i));
    settings_usb_sync();
    ota_refresh_status();
    settings_net_refresh_async();
}
