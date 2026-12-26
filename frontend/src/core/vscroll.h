/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Continuous vertical scrolling, one feel for every document (comic / PDF
 * strip, text viewer): L2 / R2 a step per tap and a steady, faster and faster
 * scroll while held; A / R1 / Right and L1 / Left most of a screen; the left
 * stick scrolls at a speed that follows its deflection. It only says how far
 * to move; the view moves and answers with vs_blocked() at an edge. */
#include "core/types.h"

#include <SDL.h>

typedef struct {
    double         g_dist, g_done;   /* glide: whole distance, px already given */
    Uint32         g_t0, g_dur;
    int            dir;              /* held L2 / R2: -1 / +1, 0 none */
    unsigned       rel;
    Uint32         press, last;
    input_action_t key;
    double         vel, fy, fx;      /* speed kept for the release tail; px not yet given, down and sideways */
} vscroll_t;

void vs_stop(vscroll_t *v);
/* A scroll key; 0 = not one, 1 = taken, 2 = taken and a new press (not a repeat). *dir: -1 up / +1 down. */
int  vs_key(vscroll_t *v, input_action_t act, int *dir);
/* Once per frame: px to move now. sideways: the stick may also move x. *stick: it is being pushed.
 * Returns 1 while anything still moves (and keeps the frames coming). */
int  vs_tick(vscroll_t *v, int sideways, int *dx, int *dy, int *stick);
void vs_blocked(vscroll_t *v);       /* the view could not move as far as asked */
