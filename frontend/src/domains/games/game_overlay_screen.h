/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include <stdint.h>
#include "core/screen.h"
#include "domains/games/games_marks.h"
#include "domains/games/games_wall.h"
const screen_vtable_t *game_overlay_screen_vtable(void);
/* Registers the games wall and the game art hub (DOMAIN_COVERS). */
void                   game_overlay_register(app_ctx_t *shell, void (*reg)(app_ctx_t *, const screen_vtable_t *));
void                   game_overlay_shutdown(void);
int                    game_overlay_running(void);   /* a game is loaded (playing or paused) */
/* Gameplay fast path (main.c, /dev/fb0 only). ok: a game plays with nothing over it, so
 * the next frame may take it (main.c then fetches the hidden framebuffer page). frame:
 * ticks the core and draws its frame into that page (full = the page is stale, force =
 * draw even without a new frame); returns retroarch_direct_draw()'s code (0 = not
 * handled, use the normal render path; 1 = nothing written; 2/3 = written, present it). */
int                    game_overlay_direct_ok(app_ctx_t *ctx);
int                    game_overlay_direct_frame(app_ctx_t *ctx, void *mem, long off, int stride, int w, int h, int full, int force);
/* The gpu draws the next frame into the page itself (then off = the page's place in the
 * framebuffer, else -1). After the frame: what must be waited for before the page may show. */
int                    game_overlay_direct_gpu(int w, int h);
int                    game_overlay_direct_later(void);   /* the same by helper threads, for a heavy game of the cpu */
void                   game_overlay_direct_view(int *w, int *h);   /* the page's size when it is smaller than the panel, else 0 */
void                   game_overlay_direct_ready(app_ctx_t *ctx, SDL_Renderer *r);   /* before it: what the fast path can't draw without a renderer */
void                   game_overlay_direct_left(void);   /* after the last direct frame, before the ui draws again */
void                  *game_overlay_direct_fence(void);
void                   game_overlay_direct_wait(void *fence);
/* The fast-forward mark: what it says (0 = none); drawn too when r is given. layer = 1: it is shown over the pages, not in them. */
int                    game_overlay_mark(app_ctx_t *ctx, SDL_Renderer *r);
int                    game_overlay_card(app_ctx_t *ctx, SDL_Renderer *r);   /* the achievement card alone */
void                   game_overlay_mark_layer(int on);
/* HUD band the next direct frames lay over each row as they write it (NULL = none; main_hud.c). */
void                   game_overlay_direct_hud(const uint32_t *px, int pitch_px, int rows, int x0, int x1);
/* Start a library game, after the bios check; fresh = not from its auto save. */
void                   game_overlay_launch(app_ctx_t *ctx, const wall_ref_t *ref, int fresh);
/* The library's place of the running game; 0 = none, or not one of the library. */
int                    game_overlay_ref(wall_ref_t *out);
/* From the save states app: the game in file `path`, from save state `slot` (games_state.h). 0 = on its way. */
int                    game_overlay_open_at(app_ctx_t *ctx, const char *path, int slot);
/* Start `core` on `path` ("" = no content) as a game of console `con`; 0 when it runs. */
int                    game_overlay_play(app_ctx_t *ctx, int con, const char *core, const char *path, const char *title);
/* The finished mark of the running game (in-game menu); NULL = not finished. */
const game_done_t     *game_overlay_done(void);
void                   game_overlay_toggle_done(app_ctx_t *ctx);
void                   game_overlay_quit(app_ctx_t *ctx);   /* auto save, unload, library (incognito wake) */
void                   game_overlay_page(app_ctx_t *ctx, SDL_Renderer *r);   /* the shell: screen and bars are drawn, nothing over them yet */
/* The side button (shell_keys.c): Recents, in a game Switch game; again: back. 1 = Recents is open already: go Home. */
int                    game_overlay_recents_key(app_ctx_t *ctx);
int                    game_overlay_playing(void);   /* a game is running, not paused */
void                   game_overlay_pause(void);     /* open the pause drawer (screen timeout) */
/* Main-loop tick on every frame (any screen): drains the "get covers" job and toasts its
 * end. Returns 1 while a job runs (the idle throttle must keep frames coming). */
int                    game_overlay_bg_tick(app_ctx_t *ctx);
