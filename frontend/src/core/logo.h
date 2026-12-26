/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include "core/font.h"
#include "core/theme.h"

/* PocketOS brand art: the pocket badge mark (badge, smiling star, sparkles),
 * the "PocketOS" lettering and the lockup of both, cut from the user's logo by
 * scripts/make-logo-assets.py into frontend/assets/logo/ (installed to
 * /usr/share/pocketos/logo). Each part has a light variant (Frost) and a dark
 * one (Onyx, Smoke: light sticker rim, light-ink "Pocket"); the theme's bg
 * picks it. The brand keeps its own colours; it is not themed further.
 *
 * Each (part, variant, height) is area-scaled once from the PNG into a cached
 * texture, so a static draw is one texture copy. logo_shutdown() frees the
 * textures (shell_destroy(), before the renderer goes). */
typedef enum { LOGO_MARK = 0, LOGO_WORDMARK, LOGO_LOCKUP, LOGO_PART_N } logo_part_t;

/* 1 when the theme's base is dark (it gets the dark variant). */
int logo_is_dark(const theme_t *th);

/* Width of `part` drawn `h` px tall; 0 when the asset is missing. */
int logo_width(logo_part_t part, int h);

/* Draws `part` `h` px tall with its top-left at (x, y), the variant `dark`,
 * opacity `alpha`. Returns the drawn width (0: asset missing, nothing drawn). */
int logo_draw(SDL_Renderer *r, logo_part_t part, int dark, int x, int y, int h, Uint8 alpha);

/* Animation path: stretches the cached `base_h` texture into `dst` at draw
 * time (no new cache entry per frame). */
void logo_draw_scaled(SDL_Renderer *r, logo_part_t part, int dark, int base_h, const SDL_Rect *dst, Uint8 alpha);

/* The mark in the theme's variant, `h` px tall at (x, y). Returns its width. */
int pocket_logo_draw(SDL_Renderer *r, const theme_t *th, int x, int y, int h);

/* The lettering in the theme's variant, `h` px tall at (x, y), opacity `alpha`.
 * Falls back to bold "Pocket" + accent "OS" text if the art is missing.
 * Returns the drawn width. */
int pocket_wordmark_draw(font_ctx_t *f, SDL_Renderer *r, const theme_t *th, int x, int y, int h, Uint8 alpha);

void logo_shutdown(void);
