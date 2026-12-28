/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Emulation settings (DOMAIN_SAVES, beside Play Time in Games; user decision 2026-12-26), four tabs (the fourth, achievements for playing without Wi-Fi, is achv_off_tab.h):
 * Save states shows every save state on the card, how much room they take, and cleans up
 * (docs/save-states-mock.html); BIOS files shows what each system needs and has (games_bios_all.c);
 * Systems lists what PocketOS plays, with emulator and folder (games_sys_all.c). */
#include "core/screen.h"

const screen_vtable_t *saves_app_vtable(void);
/* Opens it on BIOS files: every system (con -1), or with the files of that one on screen. */
void saves_app_open_bios(app_ctx_t *ctx, int con);
