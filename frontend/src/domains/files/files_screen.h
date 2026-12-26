/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include "core/screen.h"
const screen_vtable_t *files_screen_vtable(void);
/* Jump the Files roots screen to the Network (web companion) tab; the caller then shell_push()es DOMAIN_FILES. */
void files_open_network(void);
/* Files -> Network (web companion pairing: address, PIN, QR) is on screen: screen-timeout long class. */
int  files_pairing_visible(void);
/* A copy / move / delete is running on the Files worker (wi-fi stays awake). */
int  files_transfer_busy(void);
/* Once per frame from main_idle.c: finish toast, results, conflict notice. */
void files_transfer_tick(app_ctx_t *ctx, int files_on_top);
