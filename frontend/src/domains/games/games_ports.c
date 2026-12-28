/* SPDX-License-Identifier: AGPL-3.0-only */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE   /* setsid, kill, fsync, unsetenv (pkg-config sdl2 usually defines it) */
#endif
#include "domains/games/games_ports.h"
#include "domains/games/games_library.h"
#include "domains/games/games_pm_install.h"
#include "domains/games/games_time.h"
#include "domains/media/media_session.h"
#include "core/ui.h"
#include "core/dev_mode.h"
#include "domains/games/games_sysart.h"
#include "core/empty_state.h"
#include "core/icons.h"
#include "core/kb.h"
#include "core/launcher.h"
#include "core/recents.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PM_ZIP_MB "about 25 mb"

static int g_peek;     /* X without PortMaster: the panel explains first, A gets it (GM-9) */
static int g_cancel;   /* A on a running download asked once: a second A cancels */

int games_ports_con(void) { return games_sys_find("ports"); }

const char *games_ports_dir(void) {
    static char dir[512];
    const char *env = getenv("POCKET_PORTS_DIR");
    if (env && env[0]) { snprintf(dir, sizeof(dir), "%s", env); return dir; }
    games_lib_ensure();
    struct stat st;
    for (int i = 0; games_lib_root(i); ++i) {     /* first roms root that already has ports/ */
        snprintf(dir, sizeof(dir), "%.500s/ports", games_lib_root(i));
        if (stat(dir, &st) == 0 && S_ISDIR(st.st_mode)) return dir;
    }
    if (games_lib_root(0)) snprintf(dir, sizeof(dir), "%.500s/ports", games_lib_root(0));
    else if (dev_snapshot_active()) dir[0] = '\0';
    else snprintf(dir, sizeof(dir), "/mnt/SD1/roms/ports");
    return dir;
}

int games_ports_pm_installed(void) {
    static Uint32 last = 0;
    static int    cached = 0;
    Uint32 now = SDL_GetTicks();
    if (last && now - last < 1000) return cached;
    last = now ? now : 1;
    char p[600];
    const char *d = games_ports_dir();
    snprintf(p, sizeof(p), "%s/PortMaster/PortMaster.sh", d);
    cached = d[0] && access(p, R_OK) == 0;
    return cached;
}

static void basename_noext(const char *path, char *out, size_t cap) {
    const char *b = strrchr(path, '/');
    snprintf(out, cap, "%s", b ? b + 1 : path);
    char *dot = strrchr(out, '.');
    if (dot && dot != out) *dot = '\0';
}

int games_port_launch(const char *script_path, const char *title, int tab_con, int sel, char *err, size_t cap) {
    if (dev_snapshot_active()) { snprintf(err, cap, "Launch is off in snapshot mode"); return -1; }
    if (!script_path || access(script_path, R_OK) != 0) { snprintf(err, cap, "Port script not found"); return -1; }
    if (pm_install_running()) { snprintf(err, cap, "Wait for the PortMaster download to finish"); return -1; }
    /* Honest degrade: without a GPU/fbdev SDL backend a port has no way to draw. */
    if (!launcher_port_display_ready()) { snprintf(err, cap, "Ports can't start yet: this build has no graphics driver for them"); return -1; }
    char name[96];
    basename_noext(script_path, name, sizeof(name));
    media_stop_here();                            /* Unified Media Session: nothing keeps playing on this device */
    music_client_cmd("RELEASE", NULL, 0);         /* close the PCM device (runner retries) */
    char resume[600];                             /* played: who gets the time; incognito is off again when the UI is back */
    int count = !recents_paused() && !games_is_portmaster(script_path);
    snprintf(resume, sizeof(resume), "domain=games\ntab=%d\nsel=%d\nplayed=%.500s\n", tab_con, sel, count ? script_path : "");
    if (launcher_handoff("port", script_path, name, resume, err, cap) != 0) {
        music_client_cmd("ACQUIRE", NULL, 0);
        return -1;
    }
    /* Recent only, never Continue: PocketOS cannot save state inside a native port. */
    recents_add(REC_GAME, title && title[0] ? title : name, "Ports", script_path);
    return 0;
}

static void open_portmaster(app_ctx_t *ctx, int sel);
static int g_pm_sel;
static void open_portmaster_go(app_ctx_t *ctx) { open_portmaster(ctx, g_pm_sel); }

static void open_portmaster(app_ctx_t *ctx, int sel) {
    g_pm_sel = sel;
    if (shell_ask_backup(ctx, "Stop and start", open_portmaster_go)) return;   /* a port ends this program, the backup with it */
    char p[600], err[128] = "";
    snprintf(p, sizeof(p), "%s/PortMaster/PortMaster.sh", games_ports_dir());
    if (games_port_launch(p, "PortMaster", games_ports_con(), sel, err, sizeof(err)) != 0) shell_toast(ctx, err, 1);
    else shell_toast(ctx, "Starting PortMaster...", 0);
}

static void start_download(app_ctx_t *ctx) {
    char err[128] = "";
    pm_install_clear();
    if (pm_install_start(games_ports_dir(), err, sizeof(err)) != 0) shell_toast(ctx, err, 1);
}

int games_ports_on_action(app_ctx_t *ctx, input_action_t act, int n_ports, int sel) {
    const pmi_status_t *st = pm_install_status();
    int running = pm_install_running(), asked = g_cancel;
    if (!running) g_cancel = 0;   /* the download ended under "stop the download?" */
    if (act == ACT_BACK) {                        /* B: drop the question, then the peeked panel */
        if (asked) { g_cancel = 0; return 1; }
        if (g_peek) { g_peek = 0; return n_ports > 0; }   /* no ports: the panel stays, B leaves */
        return 0;
    }
    if (act == ACT_CTX) {                         /* X: PortMaster from anywhere on the tab */
        if (running) shell_toast(ctx, "PortMaster is still downloading", 0);
        else if (games_ports_pm_installed()) open_portmaster(ctx, sel);
        else { g_peek = 1; return 2; }            /* never a 25 mb download without A on the panel */
        return 1;
    }
    if (act != ACT_CONFIRM) return 0;
    if (asked && !running) return 1;              /* that A answered the question: never open / restart */
    if (!games_ports_panel_wanted(n_ports)) return 0;
    if (running && !g_cancel) { g_cancel = 1; return 1; }
    g_peek = 0;
    if (running) { g_cancel = 0; pm_install_cancel(); shell_toast(ctx, "Download cancelled", 0); }
    else if (st->state == PMI_DONE && games_ports_pm_installed()) { pm_install_clear(); open_portmaster(ctx, sel); }
    else if (games_ports_pm_installed()) open_portmaster(ctx, sel);
    else start_download(ctx);
    return 1;
}

void games_ports_peek_off(void) { g_peek = 0; g_cancel = 0; }

int games_ports_panel_wanted(int n_ports) {
    return n_ports <= 0 || g_peek || pm_install_running() || pm_install_status()->state == PMI_ERROR;
}

const char *games_ports_hint(int n_ports) {
    if (pm_install_running()) return g_cancel ? "[A] Cancel Download  [B] Keep" : "[A] Cancel Download  [L1 R1] System  [B] Back";
    if (games_ports_panel_wanted(n_ports)) {
        if (pm_install_status()->state == PMI_ERROR) return "[A] Try Again  [Y] Options  [L1 R1] System  [B] Back";
        return games_ports_pm_installed() ? "[A] Open PortMaster  [Y] Options  [L1 R1] System  [B] Back"
                                          : "[A] Get PortMaster  [Y] Options  [L1 R1] System  [B] Back";
    }
    return "[A] Play  [X] PortMaster  [Y] Options  [L1 R1] System  [B] Back";
}

const char *games_ports_cell_status(int *is_warning) {
    int ok = launcher_port_display_ready();
    if (is_warning) *is_warning = !ok;
    return ok ? "port" : "Needs GPU";
}

static void fmt_mb(char *out, size_t cap, long long b) {
    if (b < 0) b = 0;
    snprintf(out, cap, "%d.%d", (int)(b / 1000000 % 100000), (int)(b % 1000000 / 100000));
}

static int pm_art(SDL_Renderer *r, SDL_Rect box) { return games_sysart_draw(r, games_ports_con(), box); }

void games_ports_render_panel(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, int w, int h) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const pmi_status_t *st = pm_install_status();
    int running = pm_install_running(), gpu = launcher_port_display_ready();
    const char *gpu_note = gpu ? NULL : "Needs GPU: this build has no graphics driver for ports yet, so they can't start";
    char body[320];
    empty_state_t es = {PH_GAMEPAD, NULL, body, NULL, gpu_note};
    if (running) {
        char a[16], b[16];
        fmt_mb(a, sizeof(a), st->bytes);
        fmt_mb(b, sizeof(b), st->total > 0 ? st->total : 24642993LL);
        es.title = "Getting PortMaster";
        if (!strcmp(st->phase, "downloading"))
            snprintf(body, sizeof(body), "%s of %s MB (%d%%)\nIt keeps going if you leave this screen", a, b, st->pct);
        else
            snprintf(body, sizeof(body), "%s\nIt keeps going if you leave this screen", st->msg[0] ? st->msg : st->phase);
        if (g_cancel) snprintf(body, sizeof(body), "%s", ui_ab("Stop the download?\nA cancels it, B keeps it going"));
        es.action = g_cancel ? "Cancel download" : "Cancel";
        empty_state_render_art(r, f, th, x, y, w, h - 40, &es, pm_art);
        if (body[0] >= 'a' && body[0] <= 'z') body[0] = (char)(body[0] - 32);
        double frac = !strcmp(st->phase, "downloading") ? st->pct / 100.0 : (!strcmp(st->phase, "connecting") ? 0.0 : 1.0);
        kb_progress(r, th, x + w / 2 - 200, y + h - 34, 400, frac);
        return;
    }
    if (st->state == PMI_ERROR) {
        es.title = "PortMaster download failed";
        snprintf(body, sizeof(body), "%s\nNothing was installed", st->msg[0] ? st->msg : "Unknown error");
        es.action = "Try again";
    } else if (games_ports_pm_installed()) {
        es.title = "No ports yet";
        snprintf(body, sizeof(body), "Open PortMaster to download free games\nThey appear here when you come back (Wi-Fi needed)");
        es.action = "Open PortMaster";
    } else {
        es.title = "Get PortMaster";
        snprintf(body, sizeof(body), "PortMaster gets free games made to run on handhelds\nThe download is " PM_ZIP_MB " and needs Wi-Fi\nor copy PortMaster.zip to the updates folder on the card");
        es.action = "Get PortMaster";
    }
    empty_state_render_art(r, f, th, x, y, w, h, &es, pm_art);
}

/* <run>/port-result is written by pocket-port-run: exit=<code> log=<path> secs=<how long it ran>. */
static void take_port_result(app_ctx_t *ctx, const char *played) {
    const char *dir = launcher_run_dir();
    if (!dir) return;
    char p[320], line[256];
    snprintf(p, sizeof(p), "%s/port-result", dir);
    FILE *f = fopen(p, "r");
    if (!f) return;
    int code = 0, nomem = 0;
    long long secs = 0;
    char reason[128] = "";
    while (fgets(line, sizeof(line), f)) {
        if (!strncmp(line, "exit=", 5)) code = atoi(line + 5);
        else if (!strncmp(line, "secs=", 5)) secs = atoll(line + 5);
        else if (!strncmp(line, "memory=", 7)) nomem = atoi(line + 7);
        else if (!strncmp(line, "reason=", 7)) {
            snprintf(reason, sizeof(reason), "%s", line + 7);
            char *nl = strpbrk(reason, "\r\n");
            if (nl) *nl = '\0';
        }
    }
    fclose(f);
    unlink(p);
    if (played[0]) games_time_add(played, secs);
    if (nomem) { shell_toast(ctx, "This port needs more memory than the handheld has", 1); return; }
    /* 130/137/143 = quit via hotkey (SIGINT/SIGKILL/SIGTERM): not an error. */
    if (code != 0 && code != 130 && code != 137 && code != 143) {
        char msg[160];
        if (reason[0]) snprintf(msg, sizeof(msg), "Port failed: %.120s", reason);
        else snprintf(msg, sizeof(msg), "Port exited (code %d): log in SD1/.pocketos/logs/ports", code);
        shell_toast(ctx, msg, 1);
    }
}

int games_ports_take_resume(app_ctx_t *ctx, int *tab_con, int *sel) {
    char dom[24] = "", t[16] = "", s[16] = "", played[512] = "";
    if (launcher_resume_get("domain", dom, sizeof(dom)) != 0) return 0;
    launcher_resume_get("tab", t, sizeof(t));
    launcher_resume_get("sel", s, sizeof(s));
    launcher_resume_get("played", played, sizeof(played));
    launcher_resume_done();
    take_port_result(ctx, played);
    if (strcmp(dom, "games") != 0 || !t[0]) return 0;
    if (tab_con) *tab_con = atoi(t);
    if (sel) *sel = atoi(s);
    return 1;
}
