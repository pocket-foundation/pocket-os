/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The small moves of the new Console UI (ui_dots()), each begun by a press and over in 260 ms at most: the fill that
 * flows from tile to tile, the page that grows out of its tile (core/page_move.h), meters that fill dot by dot...
 * docs/ux/console-ui.md, "Moves of the new look". The rules are kept here: ease-out, the next press ends what runs, a
 * direction held down jumps, "reduced" and "off" jump too (reduced fades where a fade is given), snapshots show the end,
 * and nothing is drawn once a move is over. The pages say every frame what is chosen; what changed since the frame before
 * is found here, so their buttons know nothing about moves. */
#include <SDL.h>
#include "core/types.h"

enum { MV_FILL, MV_PAGE, MV_BAR, MV_COVER, MV_METER, MV_SIDE, MV_MENU, MV_HEART, MV_EDGE, MV_MINUTE, MV_IDEAS };

typedef struct { Uint32 t0, dur; unsigned press; int idea; } mv_t;

/* ---- the shell ---- */
void mv_press(input_action_t act);   /* before it does anything: what runs is over */
void mv_frame(void);                 /* a frame begins */
void mv_report(void);                /* scripts/test-motion.sh: which ideas moved, and since when nothing does */

/* ---- one move ---- */
int   mv_level(void);                /* 0 on, 1 reduced, 2 off: also in Classic UI and in snapshots */
int   mv_pressed(void);              /* this frame is the first after a press */
input_action_t mv_act(void);         /* which one */
/* From now on for dur ms, with "reduced" for `reduced` ms (0: not at all). 0 = it does not move. */
int   mv_start(mv_t *m, int idea, Uint32 dur, Uint32 reduced);
float mv_at(mv_t *m);                /* 0..1, 1 = over; keeps frames coming */
int   mv_on(const mv_t *m);
void  mv_seen(int idea, int runs);   /* a move that keeps its own time: runs = keep frames coming */

/* Draw only inside q (and inside what was allowed before). 0 = nothing of it shows, no mv_unclip() then. */
typedef struct { SDL_Rect was; int had; } mv_clip_t;
int   mv_clip(SDL_Renderer *r, SDL_Rect q, mv_clip_t *c);
int   mv_shows(SDL_Renderer *r, SDL_Rect q);   /* a partial frame draws only what it touches */
void  mv_unclip(SDL_Renderer *r, const mv_clip_t *c);

/* ---- a page of tiles: the fill flows from the old one to the new one, and leans against an edge ---- */
/* idea: MV_COVER makes it the move of the covers; they are drawn by their page (mv_flow_part()). */
typedef struct { int idea; mv_t m; int from, to; input_action_t dir; unsigned frame; int quiet; Uint64 left; } mv_flow_t;
/* At the start of its drawing: which tile is chosen (0..63), which way it went (ACT_NONE: it jumps), and whether a press
 * that led nowhere leans. */
void  mv_flow_see(mv_flow_t *f, int chosen, input_action_t dir, int lean);
typedef void (*mv_tile_fn)(void *ud, int id, SDL_Rect q, int foc);
void  mv_flow_tile(SDL_Renderer *r, mv_flow_t *f, int id, SDL_Rect q, mv_tile_fn draw, void *ud);
/* How far tile id is chosen, 0..1. */
float mv_flow_part(mv_flow_t *f, int id);
/* For a screen's damage(): the tiles that are to be drawn again. */
int   mv_flow_damage(mv_flow_t *f, SDL_Rect (*rect)(int id), SDL_Rect *out, int max);

/* ---- meters ---- */
enum { MV_M_VOL = 1, MV_M_BRIGHT, MV_M_OSD_VOL, MV_M_OSD_BRIGHT, MV_M_WIFI, MV_M_BT, MV_M_ROW = 16 };   /* MV_M_ROW + setting */
typedef struct { int x, y, cols, rows; float p, size; SDL_Color on, hot, off; int full; } mv_meter_t;   /* columns from `full` on are hot */
/* n columns of meter id are lit: 1 = it is on its way and drawn, 0 = at rest, the caller draws it. */
int   mv_meter(SDL_Renderer *r, int id, const mv_meter_t *m, int n, Uint32 each);

/* ---- the minute ---- */
/* dots_text() for the digits of a clock: only the dots that differ go and come. id: which clock, MV_D_*. */
enum { MV_D_HOME_H, MV_D_HOME_M, MV_D_CC_H, MV_D_CC_M, MV_D_LOCK_H, MV_D_LOCK_M, MV_D_COUNT };
void  mv_digits(SDL_Renderer *r, int id, const char *s, int x, int y, float p, SDL_Color c, int al);
int   mv_digits_on(int id);
void  mv_digits_kept(int id);   /* a frame that was not drawn because nothing changed: still on show */

/* ---- a menu that rises from behind the hint bar (core/moves_sheet.c) ---- */
/* The panel is drawn now, at q: everything between these two is moved and cut at the bar. */
void  mv_sheet_begin(SDL_Renderer *r, SDL_Rect q, mv_clip_t *c);
void  mv_sheet_end(SDL_Renderer *r, const mv_clip_t *c);
void  mv_sheet_cut(void);                                 /* a question took its place: nothing sinks */
void  mv_sheet_before(SDL_Renderer *r);                   /* the shell, before a frame: keeps the panel if it may close */
void  mv_sheet_after(SDL_Renderer *r, SDL_Color ground, int ok);   /* after the page: it sinks. ok = 0: not here */
int   mv_sheet_sinks(void);
void  mv_sheet_free(void);
