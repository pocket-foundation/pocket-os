/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include <SDL.h>
#include <stddef.h>
#include "core/recents.h"

/* Title / author of an EPUB (OPF) or PDF (info dictionary), disk cache
 * first. 1 on success (fields may be empty). */
int          eb_book_meta(const char *path, char *title, size_t tcap, char *author, size_t acap);
/* Cover texture (EPUB cover image, first comic page, first PDF page), whole,
 * at most box_w x box_w * 3 / 2 (ask its size with SDL_QueryTexture and centre
 * it in the cover box); NULL while pending or when it has none
 * (eb_cover_known tells the two apart). Budget: one decode per frame. */
SDL_Texture *eb_cover_get(SDL_Renderer *r, const char *path);
/* The new look: made for a box `box` wide, or another size the caller scales (the large one is on its way). */
SDL_Texture *eb_cover_at(SDL_Renderer *r, const char *path, int box);
/* Width of the cover box the shelf draws (<= 204): textures are made for it. */
void         eb_cover_size(int box_w);
int          eb_cover_known(const char *path);
void         eb_cover_begin_frame(void);
void         eb_cover_flush(void);
/* Cover for a book in recent activity (Home continue card), registered for REC_BOOK / REC_COMIC. */
SDL_Texture *eb_recent_art(SDL_Renderer *r, const recent_item_t *it);
