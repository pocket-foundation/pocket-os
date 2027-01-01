/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* What the files of Emulation settings share (saves_app.h). */
#include "core/screen.h"
#include "domains/games/games_state.h"
#include "domains/games/saves_scan.h"

#define SAVES_COLS 4

enum { SP_SAVES = 0, SP_BIOS, SP_SYSTEMS, SP_ACHV, SP_COUNT };
typedef struct {
    int inside;     /* 0 the games, 1 one game's saves */
    int page;       /* SP_* */
    int by_time;    /* the games: 0 biggest first, 1 last played first */
    int game, save; /* the cursors */
    int armed;      /* X was pressed once on this save */
} saves_view_t;
const saves_view_t *saves_view(void);
const save_game_t  *saves_game(void);   /* the game under the cursor, NULL = none */

/* saves_draw.c */
int  saves_page(void);                  /* whole rows of games in view */
void saves_draw(app_ctx_t *ctx, SDL_Renderer *r);
void saves_bytes(long long b, char *out, size_t cap);           /* "720 KB", "4.4 MB", "24 MB", "1.2 GB" */
void saves_count(int n, char *out, size_t cap);                 /* "1 save", "24 saves" */

/* saves_dots.c: the new look */
int  saves_dots_page(void);
void saves_dots_draw(app_ctx_t *ctx, SDL_Renderer *r);
typedef struct { const int *what; const char (*lab)[48], (*val)[32]; int n, y, armed; } saves_menu_t;
void saves_dots_sheet(app_ctx_t *ctx, SDL_Renderer *r, const save_game_t *g, const saves_menu_t *m);

/* saves_sheet.c: Y, play from here and the two clean-ups */
enum { SV_NONE = 0, SV_PLAY, SV_KEEP10, SV_ALL };
#define SAVES_KEEP 10
int  saves_sheet_open(const save_game_t *g, int inside);        /* 0 = there is nothing to do */
void saves_sheet_close(void);
int  saves_sheet_shown(void);
int  saves_sheet_action(input_action_t act);                    /* SV_* that was chosen */
const char *saves_sheet_hint(void);
void saves_sheet_render(app_ctx_t *ctx, SDL_Renderer *r, const save_game_t *g);
