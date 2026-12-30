/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include <stddef.h>
#include "core/screen.h"

/* Ports (PortMaster) for the Games wall: the ports tab, the PortMaster empty state and
 * first-use download, and the "exit and relaunch" launch handoff (core/launcher.h).
 * Port scripts are the top-level .sh files in <roms>/ports (ES-DE / PortMaster layout);
 * PortMaster itself lives in <roms>/ports/PortMaster. */

/* System index of the "ports" row in games_systems.c (-1 if absent). */
int         games_ports_con(void);
/* Ports folder used for PortMaster installs (POCKET_PORTS_DIR, else <first roms root>/ports). */
const char *games_ports_dir(void);
/* 1 when <ports>/PortMaster/PortMaster.sh exists (cached, re-checked about once a second). */
int         games_ports_pm_installed(void);

/* Launches a port script through the supervisor handoff: stops music/video, asks
 * pocket-musicd to RELEASE the PCM device, records Recent, writes the resume + launch files
 * and arms exit code 86. `tab_con` (wall tab: system index or WALL_TAB_*) and `sel` are the
 * cursor to restore. 0 on success, else -1 + reason. */
/* 1 when the games of this system run as a program of their own, without our in-game menu: PortMaster's, and PICO-8's
 * when the user's own PICO-8 is on the card (games_pico8.c). */
int  games_own_program(int con);
int  games_pico8_own(void);
int  games_port_launch(const char *script_path, const char *title, int tab_con, int sel, char *err, size_t cap);

/* X on the shelf's Ports tile: opens PortMaster. 2 = it is not there: open the tab, its page explains (A there downloads). */
int  games_ports_open_pm(app_ctx_t *ctx);
/* Buttons while the ports tab is shown, all but X and Y. Returns 1 if consumed: everything on the page below, nothing
 * on the wall. B first drops a pending "stop the download?", then that page when there are ports behind it. */
int  games_ports_on_action(app_ctx_t *ctx, input_action_t act, int n_ports, int sel);
void games_ports_peek_off(void);   /* leaving the ports tab: no peeked page, no question */
/* 1 when the tab shows the page about getting PortMaster instead of its wall. */
int  games_ports_panel_wanted(int n_ports);
const char *games_ports_hint(void);   /* hint bar copy of that page */
int  games_ports_asks(void);          /* "stop the download?" is on it */
int  games_ports_failed(void);        /* the last download failed (not: was stopped) */
/* 1 once when PortMaster has just been installed: the wall is to be read again. */
int  games_ports_take_done(void);
/* Draws that page inside the grid area (games_ports_page.c). */
void games_ports_render_panel(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, int w, int h);
/* Short status for a port cell ("port" or "needs gpu") and whether it is a warning. */
const char *games_ports_cell_status(int *is_warning);

/* After a relaunch (POCKET_RESUME=1): returns 1 with the wall tab + cursor the UI left from,
 * and toasts a failed port exit. Consumes the resume file. */
int  games_ports_take_resume(app_ctx_t *ctx, int *tab_con, int *sel);
