/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include "core/screen.h"

app_ctx_t *shell_create(font_ctx_t *font);
void       shell_destroy(app_ctx_t *ctx);
void       shell_register(app_ctx_t *ctx, const screen_vtable_t *vt);
void       shell_dispatch(app_ctx_t *ctx, input_action_t act);
void       shell_render(app_ctx_t *ctx, SDL_Renderer *r);
void       shell_frame_ticks(app_ctx_t *ctx);   /* shell_render's non-drawing work: a skipped still frame runs it alone */
const SDL_Rect *shell_frame_damage(int *n);   /* the *n rects the last shell_render drew; NULL = the whole frame */
domain_id_t shell_current(const app_ctx_t *ctx);   /* screen on top (main.c idle classes) */
int        shell_hud_wait_ms(const app_ctx_t *ctx);   /* toast / OSD: 0 sliding, ms to its next edge, -1 none */

/* main_idle.c hooks (screen off, lock). */
void shell_tick(app_ctx_t *ctx);        /* every loop, screen on or off: sleep timer, lock, screenshot */
void shell_screen_went_off(app_ctx_t *ctx);   /* backlight just went off: lock if enabled */
int  shell_buttons_locked(void);        /* side switch "lock buttons": presses neither wake nor act */
int  lock_active(void);                 /* lock screen up (main.c: 1 fps tick, even with music) */
struct SDL_Surface;
void shell_port_give(app_ctx_t *ctx, SDL_Renderer *r, struct SDL_Surface *surf);   /* a port comes next: what pocket-inputd needs to stand in (core/port_levels.h) */
