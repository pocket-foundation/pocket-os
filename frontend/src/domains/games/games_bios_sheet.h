/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Console ui bios sheet (games_bios_sheet.c): what a system (rom_path NULL:
 * every bios group, optional ones under their own label) or one game (only
 * what that game needs) expects on the card, with found / not there yet. */
#include <SDL.h>
#include "core/font.h"
#include "core/theme.h"

void games_bios_sheet_open(int con, const char *rom_path);
void games_bios_sheet_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th);
