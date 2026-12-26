/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings > connections > remote login (ssh): dropbear on/off through pocket-net ssh-*.
 * The on/off flag lives on the ROMS partition (.pocketos/ssh-enabled) so it
 * survives reboots and OTA updates; S50dropbear reads it at boot. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_net.h"
#include "core/dev_mode.h"
#include "core/fsx.h"
#include "core/osk.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define NET_BIN "/usr/libexec/pocketos/pocket-net"
#define PASS_BIN "/usr/libexec/pocketos/pocket-login-pass"

int settings_net_ssh_enabled(void) {
    if (dev_snapshot_active()) return 0;
    const char *root = getenv("POCKET_FILES_ROOT");
    char path[512];
    snprintf(path, sizeof(path), "%s/.pocketos/ssh-enabled", (root && root[0]) ? root : "/mnt/SD1");
    return access(path, F_OK) == 0;
}

static Uint32 g_pass_at;   /* when the password was read last; 0 = read it again */

static void pass_path(char *out, size_t cap) {
    const char *root = getenv("POCKET_FILES_ROOT");
    snprintf(out, cap, "%s/.pocketos/login-password", (root && root[0]) ? root : "/mnt/SD1");
}

const char *settings_net_ssh_pass(void) {
    static char pw[72];
    if (dev_snapshot_active()) return "h7mp3xqd9k";   /* made up */
    if (g_pass_at && SDL_GetTicks() - g_pass_at < 2000) return pw;
    g_pass_at = SDL_GetTicks() | 1;
    char path[512];
    pass_path(path, sizeof(path));
    pw[0] = '\0';
    FILE *fp = fopen(path, "re");
    if (!fp) return pw;
    if (!fgets(pw, sizeof(pw), fp)) pw[0] = '\0';
    fclose(fp);
    pw[strcspn(pw, "\r\n")] = '\0';
    return pw;
}

static int g_pass_open;

void settings_ssh_pass_open(void) {
    osk_cfg_t c = {.title = "Login password", .placeholder = "Type a new password", .submit = "Save", .maxlen = 63, .minlen = 8,
                   .short_msg = "Use at least 8 characters."};
    osk_open_cfg(&c, "", "At least 8 characters, no spaces.", 0);
    g_pass_open = 1;
}

void settings_ssh_pass_close(void) {
    if (g_pass_open) osk_reset();
    g_pass_open = 0;
}

int settings_ssh_pass_is_open(void) { return g_pass_open; }

/* The card first, then the system; when the system refuses, the old one is put back. */
static int pass_save(const char *pw) {
    char path[512], old[72], now[72];
    pass_path(path, sizeof(path));
    g_pass_at = 0;
    snprintf(old, sizeof(old), "%.70s\n", settings_net_ssh_pass());
    snprintf(now, sizeof(now), "%.70s\n", pw);
    int rc = fsx_write(path, now, strlen(now), NULL, 0, 1);
    if (rc == 0 && system(PASS_BIN) != 0) {
        rc = -1;
        if (old[0] != '\n') fsx_write(path, old, strlen(old), NULL, 0, 1);
    }
    g_pass_at = 0;
    return rc;
}

void settings_ssh_pass_on_action(app_ctx_t *ctx, input_action_t act) {
    osk_event_t ev = osk_action(act);
    if (ev == OSK_CANCEL) settings_ssh_pass_close();
    if (ev != OSK_SUBMIT) return;
    if (strchr(osk_text(), ' ')) { osk_set_msg("No spaces, please.", 1); return; }
    if (dev_snapshot_active() || access(PASS_BIN, X_OK) != 0) shell_toast(ctx, "Only available on the handheld", 0);
    else if (pass_save(osk_text()) != 0) { osk_set_msg("Couldn't save it. Is the card full?", 1); return; }
    else shell_toast(ctx, "Login password changed", 0);
    settings_ssh_pass_close();
}

void settings_ssh_pass_render(app_ctx_t *ctx, SDL_Renderer *r) { if (g_pass_open) osk_draw(ctx, r); }
const char *settings_ssh_pass_hint(void) { return g_pass_open ? osk_hint() : NULL; }

int settings_net_ssh_set(app_ctx_t *ctx, int on) {
    if (dev_snapshot_active() || access(NET_BIN, X_OK) != 0) {
        shell_toast(ctx, "Only available on the handheld", 0);
        return settings_net_ssh_enabled();
    }
    /* Fixed command line (no user input). dropbear starts in well under a second. */
    char cmd[128], line[128], ip[48] = "", res[24] = "";
    snprintf(cmd, sizeof(cmd), NET_BIN " ssh-toggle %s 2>/dev/null", on ? "on" : "off");
    FILE *fp = popen(cmd, "r");
    int rc = 1;
    if (fp) {
        while (fgets(line, sizeof(line), fp)) {
            line[strcspn(line, "\r\n")] = '\0';
            if (!strncmp(line, "result=", 7)) snprintf(res, sizeof(res), "%.23s", line + 7);
            else if (!strncmp(line, "ip=", 3)) snprintf(ip, sizeof(ip), "%.47s", line + 3);
        }
        rc = pclose(fp);
    }
    char msg[96];
    if (rc != 0 || strcmp(res, "ok") != 0) snprintf(msg, sizeof(msg), on ? "Remote login couldn't start" : "Remote login off");
    else if (!on) snprintf(msg, sizeof(msg), "Remote login off");
    else if (ip[0]) snprintf(msg, sizeof(msg), "Remote login on: root@%s", ip);
    else snprintf(msg, sizeof(msg), "Remote login on. Connect to Wi-Fi to use it.");
    shell_toast(ctx, msg, on && (rc != 0 || strcmp(res, "ok") != 0));
    return settings_net_ssh_enabled();
}
