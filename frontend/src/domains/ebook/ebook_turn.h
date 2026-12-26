/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include "core/screen.h"
#include <SDL.h>

/* Page-turn transition for every book kind (EPUB, PDF, comics). A turn-like key
 * is held back until the next frame: that frame first renders the page still on
 * screen into a texture, then applies the key and renders the new page into a
 * second one; if the page changed, both slide together (the old page out, the
 * new one in from the reading direction) over MO_TURN, timed from the first
 * frame actually shown (a slow first frame used to eat most of the slide).
 * Motion reduced: the old page fades; off: none. Textures live only for the turn. */
#define MO_TURN 360

int  eb_turn_defer(input_action_t act);   /* 1 = held for the next frame */
void eb_turn_cancel(void);
typedef void (*eb_body_fn)(app_ctx_t *ctx, SDL_Renderer *r);
/* Call at the start of the reader render with the body renderer. */
void eb_turn_prepare(app_ctx_t *ctx, SDL_Renderer *r, eb_body_fn body);
/* Call after the body is drawn: the old page on top while it slides. */
void eb_turn_overlay(SDL_Renderer *r, int top, int bot);
