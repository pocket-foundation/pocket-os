/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Transitions (docs/pocketos-v4-large-mock.html "motion"). Cheap on the A133P:
 * a tween is two numbers and a start time; nothing is cached or pre-rendered.
 * Frames run at full rate only while a tween runs (main.c asks motion_active()),
 * and the screen goes back to zero idle redraws the moment it ends.
 *
 * prefs ui_motion: 0 on, 1 reduced (fades only, distances 0, durations halved),
 * 2 off (every tween jumps to its end). Motion is never the only signal: the
 * end state is always drawn the same with motion off.
 *
 * Durations (ms) and easing (ease-out cubic) per the spec: */
#include <SDL.h>

#define MO_FOCUS   110   /* focus fill slides between rows / cells */
#define MO_SCROLL  140   /* list scrolls by a row offset */
#define MO_PUSH    170   /* screen push: in from +24 px with a fade; pop reverses */
#define MO_SHEET   180   /* sheet up from the bottom (close 140) */
#define MO_SHEET_OUT 140
#define MO_TAB     140   /* L1 / R1 tab content cross-slide */
#define MO_TOAST   160   /* toast fade + drop */
#define MO_NUDGE    80   /* stepper value nudge */
#define MO_PUSH_DX  24   /* screen push distance */
/* Console ui "fun" layer (docs/pocketos-v5-fun-mock.html §00 / §08): springs
 * use a back-out curve (overshoot, then settle). Reduced / off: the end pose. */
#define MO_SPRING  160   /* console focus move: back-out, ~6 % overshoot */
#define MO_LIFT    220   /* focused tile rises 4 px */
#define MO_TOGGLE  220   /* toggle knob travel + pill swell */
#define MO_POP     200   /* confirm pop: dip to 95 %, ring 2 -> 16 px */
#define MO_ENTER   160   /* staggered entry, per item */
#define MO_STAGGER  18   /* delay between entering items (6 items: done by 250 ms) */

typedef struct {
    float  from, to;
    Uint32 t0, dur;
    int    init;
    int    ease;   /* 0 ease-out cubic, 1 back-out spring (set by motion_follow) */
} motion_t;

Uint32   motion_now(void);         /* the clock of every move: SDL_GetTicks(), or the stepped one of scripts/test-motion.sh */
int      motion_step(void);        /* > 0: that clock is stepped */
void     motion_frame(void);       /* the shell: a frame begins */
unsigned motion_frames(void);      /* its number: "was this on show in the frame before?" */
int   motion_level(void);          /* 0 on, 1 reduced, 2 off */
float motion_ease(float t);        /* ease-out cubic on 0..1 */
/* Back-out on 0..1: overshoots past 1 and settles (s 1.3 ~ 6 %, 1.7 ~ 10 %). */
float motion_ease_back(float t, float s);
/* Keep frames coming for an animation that is not a motion_t (toggle bounce). */
void  motion_poke(void);
/* Start a tween from the current value to `to`. */
void  motion_to(motion_t *m, float to, Uint32 dur_ms);
/* Jump: no animation (first layout, off, or a big jump such as paging). */
void  motion_set(motion_t *m, float v);
/* Current value; keeps frames coming while it runs. */
float motion_get(motion_t *m);
/* Follow a target: when `target` changed since the last call, tween to it
 * from where the value is now. Returns the value to draw this frame. The
 * first call jumps. Use for a focus fill y, a list scroll offset, a tab x.
 * Console ui: a MO_FOCUS follow becomes the MO_SPRING back-out spring, and
 * jumps when motion is reduced or off. */
int   motion_follow(motion_t *m, int target, Uint32 dur_ms);
/* 0..1 progress of a one-shot started with motion_to(m, 1, dur) from 0. */
float motion_progress(motion_t *m);
int   motion_running(const motion_t *m);
/* Any tween ran in the last frame (main.c keeps the frame rate up). */
int   motion_active(void);
Uint32 motion_quiet_ms(void);      /* how long nothing has moved */
/* Distance for slides (0 when reduced / off). */
int   motion_dx(int px);
