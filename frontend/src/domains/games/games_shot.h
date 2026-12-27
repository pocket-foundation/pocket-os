/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Pictures of save states: the screen as it was, with the look (LCD, TV lines) and the bezel (user decision 2026-12-27).
 * An auto save also has a large one, for Recents and "Switch game", packed behind the small one in <state>.thumb
 * (games_state.h). Up to 1.0.0 there was only the small one, of the bare game; older versions read only the small one.
 * Behind the 16-byte header and the small picture: "PSTL", width, height (16 bit), packed size (32 bit), aspect x 1000
 * (16 bit), 2 spare; then zlib of RGB565 rows. All little endian. */
#include <SDL.h>
#include <stddef.h>
#include <stdint.h>

typedef struct { uint16_t *px; int w, h; float aspect; } shot_t;

#define GSHOT_W 784   /* the large picture: a card of the reel */
#define GSHOT_H 588

void games_shot_renderer(SDL_Renderer *r);              /* what the running game is drawn with; NULL before it goes */
SDL_Texture *games_shot_texture(SDL_Renderer *r);       /* UI thread: its whole screen now, SCREEN_W x SCREEN_H; NULL = none */
int games_shot_lit(void);                               /* UI thread: the game has a picture that is not (almost) all black */
uint32_t *games_shot_screen(void);                      /* UI thread: the same as ARGB pixels, to free() */
uint16_t *games_shot_pack(const uint32_t *screen, int w, int h);   /* any thread: that screen as w x h RGB565, to free() */
/* Any thread: smaller, every pixel by the area it covers (a picked one would tear the lines of an LCD or TV look). */
void games_shot_shrink(const uint32_t *in, int iw, int ih, uint32_t *out, int w, int h);
void games_shot_free(shot_t *s);
/* Any thread: small (n bytes) with the large picture behind it, to be written as one; NULL = no memory. */
void *games_shot_join(const void *small, size_t n, const shot_t *s, size_t *out_n);
/* Any thread: the picture of <state>.thumb, the large one when it has it; 0 = none. *small: only the small one. */
int  games_shot_read(const char *thumb_path, shot_t *s, int *small);
/* Fits s whole into w x h ARGB on black. crisp: pixels keep their edges when enlarged. */
void games_shot_fit(const shot_t *s, uint32_t *px, int w, int h, int crisp);
