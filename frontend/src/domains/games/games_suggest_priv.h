/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Between the files of "What to play" (games_suggest.h). */
#include "domains/games/games_suggest.h"

#define SC_W   424     /* a card */
#define SC_H   612
#define SC_RAD 26
#define SC_CX  (SCREEN_W / 2)
#define SC_CY  382
#define SC_ART_DY (-76)   /* the middle of its picture, from the middle of the card */
#define SC_LB_H 42
#define SC_PH_W 232    /* the small photo of a saved spot */
#define SC_PH_H 178

/* ---- games_suggest_card.c ---- */
typedef struct {
    unsigned  key, used;
    uint32_t *face, *label, *photo;   /* photo NULL: nothing saved */
    int       lw, aw, ah;             /* width of the label, size of the picture */
    int       w, h;                   /* of the card */
} scard_t;
scard_t  *sc_find(const pick_t *p);
/* Asks for a card; 1 = it is there. now: the page waits for it, so what the UI thread has to draw is drawn at once. */
int       sc_want(app_ctx_t *ctx, SDL_Renderer *r, const pick_t *p, int now);
void      sc_take(void);              /* once a frame: what the worker finished */
void      sc_forget(unsigned key);    /* its words changed */
const uint32_t *sc_back(SDL_Renderer *r);    /* the back of every card */
const uint32_t *sc_blank(void);              /* one that is not there yet: paper */
int       sc_busy(void);
void      sc_free(void);
void      sc_stop(void);

/* ---- games_suggest_move.c ---- */
typedef enum { SM_STAND = 0, SM_OPEN, SM_NEXT, SM_PREV, SM_TURN, SM_WALL } sm_how_t;
void      sm_show(const pick_t *deck, int n, int i, sm_how_t how, int quick);   /* the hand changed: how the cards get there */
void      sm_gather(const pick_t *deck, int n, int i);   /* shuffle: the cards that lie there go together; then the new hand is given */
int       sm_shuffling(void);         /* 2 = the trick is over, the new top card may turn; 3 = and it waited long enough */
void      sm_shuffle_end(void);
void      sm_forward(int on);         /* A: the top card straightens and comes nearer */
int       sm_forward_done(void);
int       sm_moving(void);
void      sm_draw(app_ctx_t *ctx, SDL_Renderer *r, const pick_t *deck, int n, int i);
SDL_Rect  sm_art(const scard_t *c);   /* where the picture of the top card is on the screen, as a square */
void      sm_free(void);

/* ---- games_suggest_dots.c: the new look ---- */
#define SD_W   340     /* a card without a cover, and the back */
#define SD_H   440
#define SD_TW  628     /* the tile they lie in */
#define SD_TH  692
SDL_Texture *sd_face(app_ctx_t *ctx, SDL_Renderer *r, const pick_t *p, const uint32_t *art, int *w, int *h);
SDL_Texture *sd_back(SDL_Renderer *r);
void      sd_page(app_ctx_t *ctx, SDL_Renderer *r, const pick_t *p, int n, int i, int busy, const char *what);   /* the words, over the cards */
void      sd_none(app_ctx_t *ctx, SDL_Renderer *r, int finished, const char *what);
void      sd_free(void);
