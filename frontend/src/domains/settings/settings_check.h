/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* "Check the controls" (Settings, Buttons): the lower half of the handheld, what works lights up
 * (docs/ux/03-system-flows-and-states.md "Check the controls", look: docs/controller-test-mock.html).
 * settings_check.c        the page: what comes in (core/pad_test.h), holding to leave, lights
 * settings_check_judge.c  what it finds out and says; knows no SDL and no clock (scripts/test-controls.sh)
 * settings_check_pics.c   the ready-made pictures (scripts/gen-controls.py)
 * settings_check_draw.c   the drawing in Classic UI, and which parts have to be drawn again
 * settings_check_dots.c   the same parts in the new look: flat and dots, only cross, buttons and sticks stay solid
 * settings_check_text.c   the words: middle, under the sticks, bottom */
#include <stddef.h>
#include <stdint.h>

enum { CK_UP, CK_DOWN, CK_LEFT, CK_RIGHT, CK_A, CK_B, CK_X, CK_Y, CK_L1, CK_L2, CK_R2, CK_R1, CK_L3, CK_R3, CK_MENU, CK_SELECT, CK_START,   /* the last three: left to right on the handheld */
       CK_F1, CK_F2, CK_VOLUP, CK_VOLDN, CK_HOME, CK_N, CK_SWITCH = CK_N };
#define CK_TOTAL (CK_N + 3)     /* and the side switch and two sticks */
#define CK_BINS 48              /* directions a stick is looked at in */
#define CK_FULL 0.86f           /* that far out counts as the edge */

typedef struct { int n, down, stuck; long t0; } ck_btn_t;   /* n presses */
enum { CK_IDLE = 0, CK_ROLL, CK_OK, CK_SHORT, CK_OFF };   /* a stick: untouched, being rolled, fine, misses a side, rests off centre */
typedef struct {
    float x, y, bin[CK_BINS], turn, ang, rx, ry;   /* -1..1, y down; turn: radians rolled; rx ry: where it rests */
    int   on_edge, moved, rests, v, side;          /* side 0..7 clockwise from the right, -1 = no one side */
    uint64_t gap;                                  /* directions it does not reach, once that is certain */
    long  quiet;
} ck_stick_t;
typedef struct {
    ck_btn_t b[CK_N];
    ck_stick_t s[2];
    int  sw, sw_seen, last;      /* sw: 1 = the side switch is up, whatever that is set to mean; last: CK_* or CK_SWITCH, -1 */
    long last_t;
    int  hold, ready;            /* the button held to leave or to calibrate, -1; ready: let go now */
    float hold_p;                /* 0..1 */
} ck_state_t;

int  ck_id(const char *name);                /* pocket-inputd's name -> CK_*, -1 */
const char *ck_name(int id);
void ck_reset(ck_state_t *c, long now);
void ck_press(ck_state_t *c, int id, long now);
void ck_held(ck_state_t *c, int id, long now);      /* down already when the page opened */
int  ck_release(ck_state_t *c, int id, long now);   /* 1 = that was a full hold: leave, or calibrate for X */
void ck_switch(ck_state_t *c, int up, int first, long now);
void ck_stick(ck_state_t *c, int right, float x, float y, long now);
int  ck_tick(ck_state_t *c, long now);              /* 1 = something is going on: tick again soon */
int  ck_bad(const ck_btn_t *b);
int  ck_stick_bad(const ck_state_t *c);
int  ck_count(const ck_state_t *c);
typedef struct { int warn; char head[48], body[160]; } ck_msg_t;
void ck_message(const ck_state_t *c, long now, ck_msg_t *m);
int  ck_verdict(const ck_stick_t *s, char *out, size_t cap);   /* 0 quiet, 1 plain, 2 warning */

/* ---- drawing ---- */
#include <SDL.h>
#include "core/screen.h"
#define CK_BG(ctx) (app_theme(ctx)->bg)
extern const SDL_Color CK_TEXT, CK_MUTED, CK_DIM, CK_CREAM, CK_YELLOW, CK_INK;
void ck_text(app_ctx_t *ctx, SDL_Renderer *r, const char *s, int x, int base, int px, int style, SDL_Color c, int align);   /* on a base line; align -1 0 1 */
void ck_draw_mid(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c, const ck_msg_t *m);
void ck_draw_verdict(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c, int right);
void ck_draw_foot(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c);
void ck_draw(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c, long now);
int  ck_draw_damage(const ck_state_t *c, long now, SDL_Rect *out);
void ck_mark(app_ctx_t *ctx, SDL_Renderer *r, int x, int y);   /* a fault */
/* The pictures. Pairs: dark, light; fours: + down. */
enum { P_DECK, P_CAPSH, P_RING, P_GLOW, P_HOME, P_KNOB = P_HOME + 2, P_SIDE = P_KNOB + 2, P_PILL = P_SIDE + 2, P_SMALL = P_PILL + 4, P_SH1 = P_SMALL + 4,
       P_SH2 = P_SH1 + 4, P_ROUND = P_SH2 + 4, P_N = P_ROUND + 8 };
void ck_load(app_ctx_t *ctx, SDL_Renderer *r);
SDL_Texture *ck_pic(int p);
void ck_put(SDL_Renderer *r, int p, int x, int y, int ox, int oy);
void ck_ticks(SDL_Renderer *r, const ck_stick_t *s, int k, int cx, int cy);
void ck_cap(SDL_Renderer *r, const ck_stick_t *s, int cx, int cy, int dn);
#define CK_WAIT 170   /* light mode: how bright a part is that was not pressed yet, of 255 */
void ck_cross(SDL_Renderer *r, const ck_state_t *c, int cx, int cy, int flip);   /* flip: the arms that work are the dark ones */
enum { B_TOP, B_LEFT, B_RIGHT, B_PAD, B_ABXY, B_F, B_KEYS, B_MID, B_S0, B_S1, B_V0, B_V1, B_FOOT, B_N };   /* the parts of the screen */
void ck_dots_base(app_ctx_t *ctx, SDL_Renderer *r);
void ck_dots_part(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c, int part, const ck_msg_t *m);
int  ck_draw_load_some(SDL_Renderer *r);     /* a picture of the stick more; 0 = all there */
void ck_draw_free(void);

/* ---- the page (settings_ctrl.c) ---- */
void check_open(void);
int  check_on_action(app_ctx_t *ctx, input_action_t act);   /* 0 = closed */
void check_render(app_ctx_t *ctx, SDL_Renderer *r);
int  check_damage(app_ctx_t *ctx, SDL_Rect *out);
int  check_frame_ms(void);
int  check_tick(app_ctx_t *ctx, int visible);   /* each round of the main loop; 1 = leave, 2 = calibrate the sticks */
