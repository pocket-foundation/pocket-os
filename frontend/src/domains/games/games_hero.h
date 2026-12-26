/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The focused game's own picture, off the shelf: the whole cover at panel size in
 * the console panel and modern's strip (docs/ux/02-content-and-utility-apps.md §1.1b).
 * The wall's cached cover, enlarged, shows at once; when the focus rests the worker
 * makes a sharp one that takes its place in the same rectangle. One texture. */
#include <SDL.h>
#include "core/theme.h"
#include "domains/games/games_library.h"

/* Draws `rom`'s cover whole and centred in box (corners rad), or the system's
 * picture (icon px a side) when it has none. A cover not decoded yet leaves the
 * box empty. rest = the focus stands still, so the card may be read. */
void games_hero_draw(SDL_Renderer *r, const theme_t *th, const game_rom_t *rom, SDL_Rect box, int rad, int icon, int rest);
/* Colour family of that picture, kept while the next one is not known. Settled by
 * games_hero_look(), which the draw also calls: look first, then paint the card. */
int  games_hero_look(SDL_Renderer *r, const game_rom_t *rom, SDL_Rect box, int rad, int rest);
/* That family as an opaque card: text and muted text reach 4.5:1 on it. */
SDL_Color games_hero_card(const theme_t *th, int fam);
void games_hero_free(void);   /* before the renderer goes */
