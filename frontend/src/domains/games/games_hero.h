/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The focused game's own picture, off the shelf: the whole cover at panel size in
 * the console panel and modern's strip (docs/ux/02-content-and-utility-apps.md §1.1b).
 * The wall's cached cover, enlarged, shows at once; when the focus rests the worker
 * makes a sharp one that takes its place in the same rectangle. One texture. A port's
 * panel goes straight to its screenshot, never to its cover first (games_cover_shot()). */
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
/* Where that picture stood on the page drawn last; 0 = it was not there. games_hero_gone(): a new page begins. */
int  games_hero_at(const char *path, SDL_Rect *out);
int  games_hero_shows(int *w, int *h);   /* after look: 0 nothing yet, 1 it has no picture, 2 one of w x h */
void games_hero_gone(void);
void games_hero_stands(const char *path, SDL_Rect box);   /* another part of the page drew it there */
/* The same picture for another box, to be drawn by the caller at any size: *w x *h, NULL = no cover or not read yet. */
SDL_Texture *games_hero_big(SDL_Renderer *r, const game_rom_t *rom, SDL_Rect box, int rad, int *w, int *h);
void games_hero_icon(SDL_Renderer *r, const theme_t *th, const game_rom_t *rom, SDL_Rect box, int icon);   /* its system's picture */
void games_hero_free(void);   /* before the renderer goes */
