/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include "core/recents.h"
#include "domains/games/games_library.h"

#define COVER_W 228
#define COVER_H 190

/* Real cover art for the wall: gamelist <image>, ES-DE downloaded_media
 * (covers, 3dboxes, miximages, screenshots, titlescreens) or <system>/images|media/covers.
 * Decoded lazily on a worker thread (games_cover_job.c: PNG/JPEG via vendored
 * stb_image), box-downscaled to 228x190 (aspect preserved, transparent letterbox)
 * and kept in a 32-entry LRU; a landed cover wakes the main loop. Returns NULL
 * while pending or when the ROM has no art (the caller then draws the
 * placeholder). Valid until games_cover_flush(). begin_frame takes finished decodes. */
void         games_cover_begin_frame(void);
SDL_Texture *games_cover_get(SDL_Renderer *r, const game_rom_t *rom);
void         games_cover_flush(void);
int          games_cover_pending(const game_rom_t *rom);   /* 1 while its art is being decoded */
/* 1 when a system has any picture at all: a gamelist <image> or a used art folder. */
int          games_cover_any(int con);
unsigned     games_cover_gen(void);   /* +1 per flush: keys textures baked from covers */
/* Drops the decodes not done yet (a game starts: the worker must not compete). */
void         games_cover_cancel(void);
/* Same, and *src = the art's own box inside the letterboxed texture (fit it
 * whole elsewhere with that box). */
SDL_Texture *games_cover_get_src(SDL_Renderer *r, const game_rom_t *rom, SDL_Rect *src);
/* What the cache knows about a game's cover. ask 0 = only look: never touches the
 * card and starts no decode (the focus is moving). */
typedef enum { COVER_UNKNOWN = 0, COVER_PENDING, COVER_NONE, COVER_READY } cover_state_t;
typedef struct {
    SDL_Texture *tex;
    SDL_Rect     src;      /* the art inside tex */
    int          iw, ih;   /* the picture's own size */
    int          fam;      /* the colour family (FAM_*, core/fun.h) nearest to it */
    unsigned     serial;   /* a new one for every decode */
} cover_look_t;
cover_state_t games_cover_look(SDL_Renderer *r, const game_rom_t *rom, int ask, cover_look_t *out);
int           games_cover_file(const game_rom_t *rom, char *out, size_t cap);   /* its picture's path for games_cover_job.h (looks at the card) */
/* A port's screenshot, when the picture above is another one; 0 for every other system. */
int           games_cover_shot(const game_rom_t *rom, char *out, size_t cap);
/* Same cache keyed by an image path (review list, previews); NULL while pending. */
SDL_Texture *games_cover_get_file(SDL_Renderer *r, const char *path);
void         games_cover_forget_file(const char *path);
/* Cover for a ROM known only by its path (no library scan); 1 + out on success. */
int          games_cover_find_path(const char *path, char *out, size_t cap);
/* recents_art provider (core/recents.h): game rows get their cover. */
SDL_Texture *games_cover_for_recent(SDL_Renderer *r, const recent_item_t *it);
