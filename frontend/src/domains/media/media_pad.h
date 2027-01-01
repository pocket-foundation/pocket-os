/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* What every key of the players does now, worked out once (media_pad.c) and drawn in two looks: the controller of
 * Classic UI (media_pad.c) and the tiles of the new Console UI (media_dots_keys.c). */
#include <SDL.h>

enum { P_A, P_B, P_X, P_Y, P_UP, P_DOWN, P_LEFT, P_RIGHT, P_L1, P_R1, P_L2, P_R2, P_F1, P_F2, P_R3, P_COUNT };
typedef struct { char label[28], val[48]; int has_val, quiet; } pad_key_t;
typedef struct {   /* all that is seen: compared as a whole, so it is cleared first */
    pad_key_t k[P_COUNT];
    char pos[16], dur[16], title[200];
    int  frac;      /* of the time line, in 1/1000; -1 no time */
    int  lit, swap, px, tpx, y;
} pad_t;

void media_pad_fill(pad_t *p, int is_music, int idle, int fs, const char *back);   /* idle: nothing is loaded at all */
int  media_pad_lit(void);   /* the key pressed a moment ago, -1 none */
