/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include "core/screen.h"
const screen_vtable_t *settings_screen_vtable(void);
/* Opens settings -> network -> wi-fi panel (call after pushing DOMAIN_SETTINGS). */
void settings_open_wifi(app_ctx_t *ctx);
void settings_open_bt(app_ctx_t *ctx);     /* Control Center X on bluetooth: network -> bluetooth panel */
void settings_open_wallpaper(void);        /* Control Center START on wallpaper: the picker */
int  settings_wallpaper_open(void);        /* the picker is on screen */
int  settings_plain_bg(void);              /* it, or "Check the controls": no wallpaper behind the page */
/* Opens settings -> date & time (call after pushing DOMAIN_SETTINGS); edit_date
 * also opens the date editor, which goes on to the time on an unset clock. */
void settings_open_datetime(app_ctx_t *ctx, int edit_date);
/* Shell, once per frame: toasts for finished clock set / sync jobs. */
void settings_time_tick(app_ctx_t *ctx);
/* "1.3.0 \xC2\xB7 slot a": version from /etc/pocketos/version, slot from pocket-update (async). */
#include <stddef.h>
void settings_build_info(char *out, size_t cap);
/* Settings -> controls (settings_ctrl.c): a live panel is open (stick view or
 * the button-mapping countdown): main.c keeps redrawing. */
int settings_controls_animating(void);
/* HOME is the hotkey modifier or a single-press hotkey: the shell's HOME
 * functions step aside (shell/shell_keys.c). */
int settings_home_is_hotkey(void);
void settings_controls_start(void);   /* once at the start of the UI: the A / B swap of 1.0.0 leaves the games (ctrl_conf.h) */
/* Settings -> system (settings_sys.c, docs/system-maintenance.md). Shell, every
 * frame on any screen: results of finished update / backup jobs. */
void settings_sys_frame(app_ctx_t *ctx);
/* Once after boot: "updated to vX" / "update failed, kept vY". 1 = toast shown. */
int  settings_sys_boot_result(app_ctx_t *ctx);
void settings_sys_low_space(app_ctx_t *ctx);   /* one toast per boot below 500 MB free */
int  settings_backup_running(void);
void settings_backup_stop(void);                /* its unfinished file goes too */
int  settings_sys_busy(void);                   /* download / install / backup running: keep the screen on */
/* Automatic updates (settings_update_auto.c). main_idle.c, every frame: loads the
 * cached result once, then at most once a minute decides whether a check or a
 * download is due. Returns at once while a game runs. */
void settings_update_auto(app_ctx_t *ctx, int screen_off, int game_running);
int  settings_update_background(void);          /* a download the policy started runs: keep wi-fi awake, not the screen */
int  settings_update_waiting(void);             /* an update is available or ready and not skipped (the dot) */
void settings_sys_shutdown(void);               /* shell_destroy: stop a running helper before SDL_Quit */
/* First-boot setup wizard (settings_setup.c): call after pushing DOMAIN_SETTINGS. */
void settings_open_setup(app_ctx_t *ctx);
