/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include <stdint.h>

#include "core/font.h"
#include "core/theme.h"

/* Shared, controller-first empty state.
 *
 * Every screen renders this instead of inventing placeholder rows or showing a
 * bare "not found" string.  Body text may contain '\n' to force a line break;
 * each line is centred.  `action` and `hint` are optional (pass NULL).
 *
 *   [ icon ]
 *    Title
 *    Body line 1
 *    Body line 2
 *   [ Action ]
 *    hint
 */
typedef struct {
    uint32_t    icon;    /* Phosphor codepoint, e.g. PH_MUSIC */
    const char *title;   /* short headline, title case */
    const char *body;    /* supporting copy, '\n' separated */
    const char *action;  /* optional pill label, e.g. "Open Settings" */
    const char *hint;    /* optional keycap hint, e.g. "[A] Open  [B] Back" */
} empty_state_t;

/* Render centred inside (x, y, w, h).  Automatically uses a compact layout
 * when the available height is small (cards, split panes). */
void empty_state_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th,
                        int x, int y, int w, int h, const empty_state_t *es);
/* The same with a picture of the caller's in place of the icon; art() returns 0 = it has none, the icon shows. */
void empty_state_render_art(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w, int h,
                            const empty_state_t *es, int (*art)(SDL_Renderer *r, SDL_Rect box));
