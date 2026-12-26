/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Pictures of save states: <state file>.thumb (games_state.h), read on first
 * use and kept in a small cache keyed by the state's path. */
#include <SDL.h>

#define GTHUMB_W 176
#define GTHUMB_H 132

/* A frame that may show many: reads at most a few per frame, the rest come with
 * the next ones (it keeps the frames coming). Not called: reads at once. */
void         games_thumbs_begin(void);
void         games_thumbs_end(void);
/* NULL = no picture, or not yet (*wait = 1). *mark: saved with cheats on. wait, mark may be NULL. */
SDL_Texture *games_thumb(SDL_Renderer *r, const char *state_path, int *mark, int *wait);
void         games_thumbs_flush(void);   /* files changed, or the screen closed */
