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
int  games_port_launch(const char *script_path, const char *title, int tab_con, int sel, char *err, size_t cap);

/* Ports-tab input (called only while the ports tab is shown). Returns 1 if consumed, 2 for X
 * without PortMaster: the tab's panel is to be shown (it explains; A there downloads). B
 * first drops a pending cancel question, then that peeked panel. */
int  games_ports_on_action(app_ctx_t *ctx, input_action_t act, int n_ports, int sel);
void games_ports_peek_off(void);   /* leaving the ports tab: no peeked panel, no question */
/* Hint bar copy for the ports tab. */
const char *games_ports_hint(int n_ports);
/* 1 when the ports tab should show the PortMaster panel instead of the grid. */
int  games_ports_panel_wanted(int n_ports);
/* Draws the PortMaster panel (empty state, download progress or error) inside the grid area. */
void games_ports_render_panel(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, int w, int h);
/* Short status for a port cell ("port" or "needs gpu") and whether it is a warning. */
const char *games_ports_cell_status(int *is_warning);

/* After a relaunch (POCKET_RESUME=1): returns 1 with the wall tab + cursor the UI left from,
 * and toasts a failed port exit. Consumes the resume file. */
int  games_ports_take_resume(app_ctx_t *ctx, int *tab_con, int *sel);
