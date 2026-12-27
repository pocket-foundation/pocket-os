/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The opening of a game: its cover steps forward from where it stood while the page goes dark,
 * waits there (moving dots when it takes longer), and the game's first picture fades in over it.
 * Loading a core holds the UI thread, so it starts once the cover stands (docs/game-launch-mock.html). */
#include "core/screen.h"
#include "domains/games/games_library.h"

void games_open_start(app_ctx_t *ctx, const game_rom_t *rom);   /* A was pressed */
/* Right after start: it comes from `at` on the page. pic: a picture of the game there (the caller keeps it until the
 * opening is over), which grows over the screen instead of the cover; NULL = the cover stands there. */
void games_open_from(SDL_Texture *pic, SDL_Rect at);
int  games_open_due(void);        /* 1 once, when the cover stands on the screen: load now, between these two */
void games_open_load_begin(void);
void games_open_load_end(void);
void games_open_stop(app_ctx_t *ctx);        /* it could not start, or something is asked first */
int  games_open_active(void);     /* from A until the game stands alone */
void games_open_render(app_ctx_t *ctx, SDL_Renderer *r);   /* before the game runs */
void games_open_over(app_ctx_t *ctx, SDL_Renderer *r, int picture);   /* over the running game; picture: it shows one, not black (a PSP or disc game loads behind black) */
int  games_open_fades(void);      /* the game's first picture comes up: it stands still until it is alone */
void games_open_free(void);       /* before the renderer goes */

/* ---- leaving a game: the same backwards (user decision 2026-12-27) ----
 * The game fades back into its cover, or steps back into its card of the reel; behind that it is saved and closed; then
 * the cover goes back to its place while the page comes up. */
int  games_leave_start(const game_rom_t *rom, const SDL_Rect *card);   /* card: its place in the reel, NULL = its cover. 0 = no effect: close at once */
int  games_leave_active(void);
void games_leave_render(app_ctx_t *ctx, SDL_Renderer *r);   /* the game is still there */
int  games_leave_due(void);       /* it is covered: close it now */
void games_leave_page(app_ctx_t *ctx, SDL_Renderer *r);     /* the page is drawn, bars and all, for the first time: kept, and covered again */
int  games_leave_backs(void);     /* the page comes up: games_leave_back() draws the screen */
int  games_leave_back(app_ctx_t *ctx, SDL_Renderer *r);     /* 1 = that was the last frame */
void games_leave_free(void);      /* also before the renderer goes */
