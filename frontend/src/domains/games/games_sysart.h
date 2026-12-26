/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>

/* System icons for the games shelf: <ES-DE folder>.png ("favorites.png" for
 * the favorites tab), any size, alpha kept. Shipped in the image at
 * /usr/share/pocketos/system-icons (repo: frontend/assets/system-icons);
 * <POCKET_FILES_ROOT or /mnt/SD1>/.pocketos/system-icons/ overrides per file.
 * Draws the picture fitted (aspect kept) and centred in box; returns 0
 * when there is no picture, so the caller draws the pixel badge instead.
 * ("favorites.png" for favorites, "playtime.png" for play time). tab_con: a system index, or WALL_TAB_FAV /
 * WALL_TAB_TIME / WALL_TAB_ALL. */
int  games_sysart_draw(SDL_Renderer *r, int tab_con, SDL_Rect box);
void games_sysart_shutdown(void);   /* before the renderer goes */
