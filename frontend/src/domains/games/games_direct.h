/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include "core/screen.h"
/* "retroarch" for PortMaster libretro ports (usr/bin/retroarch, docs/portmaster-integration.md
 * §12): the shim starts this UI with POCKET_DIRECT_CORE=<core .so> and POCKET_DIRECT_CONTENT=
 * <file or empty>; the games screen plays that core straight away (in-process libretro host,
 * pause drawer and all) and quitting the game exits the process back to the port script. */
int  games_direct_start(app_ctx_t *ctx);   /* 1 if direct mode took over the games screen */
int  games_direct_on(void);     /* this process runs that one core and nothing else */
void games_direct_quit(void);              /* game quit: in direct mode, end the UI process */
