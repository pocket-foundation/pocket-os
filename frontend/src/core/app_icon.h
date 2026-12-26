/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>

/* App pictures for Console Home's tiles: <name>.png ("games", "music", "video",
 * "reader", "files", "settings"; any size, alpha kept). Shipped in the image at
 * /usr/share/pocketos/app-icons (repo: frontend/assets/app-icons);
 * <POCKET_FILES_ROOT or /mnt/SD1>/.pocketos/app-icons/ overrides per file.
 * Draws the picture fitted (aspect kept) and centred in box; returns 0 when
 * there is none, so the caller draws its own icon. Loaded once per name. */
int  app_icon_draw(SDL_Renderer *r, const char *name, SDL_Rect box);
void app_icon_shutdown(void);   /* before the renderer goes */
