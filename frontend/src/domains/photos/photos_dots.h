/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Photos in the new look (ui_dots()), on the kit in core/dkit.h: photos_dots.c (the wall), photos_dots_view.c (what lies
 * over a photo, the Y menus). State, keys and loading stay in the files of the classic look, which branch here once. */
#include "core/dkit.h"
#include "domains/photos/photos_priv.h"

void phd_wall(app_ctx_t *ctx, SDL_Renderer *r);
/* Over the photo (or instead of one that cannot be shown): its line, the keys, where it is among the others. */
void phd_view(app_ctx_t *ctx, SDL_Renderer *r);
void phd_cant(app_ctx_t *ctx, SDL_Renderer *r, const char *title, const char *why);
void phd_wall_menu(app_ctx_t *ctx, SDL_Renderer *r);
void phd_view_menu(app_ctx_t *ctx, SDL_Renderer *r);
void phd_trash_menu(app_ctx_t *ctx, SDL_Renderer *r, int idx, int nk, int sel, int full);
void phd_hints(app_ctx_t *ctx, SDL_Renderer *r, const char *hints, const char *meta);   /* the hint bar of a full screen page */
/* "9 photos, 2 albums", "18 Dec 2026, 3.4 MB": what is known about an entry (photos_grid.c). */
void ph_album_facts(const ph_entry_t *e, char *out, size_t cap);
void ph_photo_facts(const ph_entry_t *e, char *out, size_t cap);
