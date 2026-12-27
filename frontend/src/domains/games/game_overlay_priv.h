/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The games screen's own state, shared by game_overlay_screen.c (runs, pauses and quits a game) and
 * game_overlay_open.c (starts one, switches to another). */
#include "domains/games/game_overlay_screen.h"

typedef enum {
    STATE_LIBRARY = 0,
    STATE_PLAYING = 2,
    STATE_PAUSE   = 3,
    STATE_RESUME  = 4,   /* core loaded, "continue where you left off?" shown, not ticking */
    STATE_REWIND  = 5,   /* the film strip (games_rewind.h) over the stopped game */
    STATE_CLOSES  = 6,   /* left: it goes back behind its cover, then it is saved and closed (games_open.h) */
} games_state_t;

enum { THEN_START = 0, THEN_PORT, THEN_CONTINUE, THEN_FRESH, THEN_SWITCH };
enum { SPOT_NONE = 0, SPOT_SAVING, SPOT_SAVED, SPOT_FAILED };

typedef struct {
    games_state_t state;
    int        fresh;        /* this launch skips the auto save (Y > start fresh) */
    int        at, ask_at;   /* this launch starts from that save state (save states app); the next one asked for */
    wall_ref_t pending;      /* the game waiting behind the bios sheet, or behind its cover (games_open.h) */
    int        then;         /* what follows once that cover stands: THEN_* */
    wall_ref_t run;          /* the running game in the library */
    Uint32     sram_at;      /* the game's own save is written then, once the reel stands (0 = nothing to write) */
    int        spot;         /* switching: how far saving this game's spot is, SPOT_* */
} game_overlay_t;
extern game_overlay_t GO;

/* game_overlay_open.c */
void game_overlay_music_started(void);
void game_overlay_start_core(app_ctx_t *ctx, const wall_ref_t *ref);          /* the bios question is answered */
void game_overlay_open_then(app_ctx_t *ctx, const wall_ref_t *ref, int then);
int  game_overlay_opening(void);          /* the cover is on its way, over the library or over the game that is left */
void game_overlay_opened(app_ctx_t *ctx);     /* main loop: once the cover stands, what takes time */
void game_overlay_switch(app_ctx_t *ctx);     /* to the game picked in the reel */
/* game_overlay_screen.c */
void game_overlay_load(app_ctx_t *ctx, const wall_ref_t *ref);
void game_overlay_unload(app_ctx_t *ctx, int save);
void game_overlay_begin(app_ctx_t *ctx);
void game_overlay_start_fresh(app_ctx_t *ctx);
