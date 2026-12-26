/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Screen timeout: one idle clock, dim -> off. It never suspends:
 * a dark, locked screen is the resting state (user decision 2026-12-26)
 * (docs/ux/screen-timeout.md §8). No hardware access here: main.c applies the
 * returned state and idle_level() to the backlight. Domains may hold the
 * balanced counters; nothing here reads or writes the backlight. */

typedef enum { IDLE_ON, IDLE_DIM, IDLE_OFF } idle_state_t;

#define IDLE_DIM_LEAD_MS  5000u    /* dim for the last 5 s */
#define IDLE_LONG_MS      300000u  /* game / reader / pairing: at least 5 min */
#define IDLE_DIM_PCT      20       /* of the user brightness: clearly visible, phone-like (2026-12-12; was 40) */

void         idle_set_clock(unsigned (*now_ms)(void)); /* default: time of the last idle_tick */
void         idle_init(int timeout_s);   /* 0 = never */
void         idle_set_timeout(int s);    /* settings row, applies now */
int          idle_timeout(void);         /* seconds, 0 = never */
int          idle_input(void);           /* call for every input; 1 = swallow it */
void         idle_input_up(void);        /* a button was released (ends the wake swallow) */
void         idle_poke(void);            /* activity that is never swallowed (vol keys, game pad) */
void         idle_inhibit(int delta);    /* +1/-1 block: never dim (balanced counter) */
void         idle_relax(int delta);      /* +1/-1 long: max(T, 300 s) */
idle_state_t idle_tick(unsigned now_ms); /* once per frame; returns state */
idle_state_t idle_state(void);
int          idle_level(void);           /* backlight, percent of the user's brightness */
int          idle_animating(void);       /* a fade is running: main.c keeps full frame rate */
void         idle_resume(void);          /* after suspend: state on, clock = now */
/* Display off now (REQ §5.4.2): dark until the next input, even while a video
 * or a block holds dimming off. */
void         idle_force_off(void);
int          idle_forced(void);          /* off because of idle_force_off() */
