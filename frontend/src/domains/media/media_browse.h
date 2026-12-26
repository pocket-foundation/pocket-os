/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include "core/screen.h"

void        media_browse_on_action(app_ctx_t *ctx, input_action_t act);
void        media_browse_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *media_browse_hint(const app_ctx_t *ctx);
const char *media_browse_crumb(const app_ctx_t *ctx);
const char *media_browse_meta(const app_ctx_t *ctx);
void        media_browse_invalidate(void); /* rebuild the cached list on the next frame */

/* Playlists (media_pl.c calls these after an edit). */
void        media_browse_move_start(void);                   /* move mode on the focused playlist row */
void        media_browse_open_playlist(const char *name);    /* Playlists tab, inside that playlist */
void        media_browse_playlist_renamed(const char *old, const char *to);   /* to NULL = deleted */
