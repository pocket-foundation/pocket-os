/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* main.c side of the screen timeout (docs/ux/screen-timeout.md): feeds input to
 * core/idle.c, derives the block / long / busy classes from the domains, drives
 * the backlight. Also applies the saved cpu profile at boot. */
#include <SDL.h>
#include "core/screen.h"

void main_idle_init(void);
/* Dispatch one input action through the idle clock: the waking press is
 * swallowed, volume keys work with the screen off without waking it. */
void main_idle_dispatch(app_ctx_t *shell, input_action_t act);
int  main_idle_press(void);      /* raw press without an action (power key down): 1 = swallow */
void main_idle_release(void);    /* any button released */
/* Once per loop after input. Returns 1 while the screen is off: skip render + blit. */
int  main_idle_frame(app_ctx_t *shell, int handheld);
int  main_idle_off(void);
int  main_idle_edge_pending(void);   /* the idle state changed since the last main_idle_frame: do not sleep */
int  main_idle_animating(void);  /* a fade runs: keep full frame rate */
void main_idle_overlay(SDL_Renderer *r);   /* desktop preview: black veil for dim / off */
void main_idle_backlight(void);  /* handheld: after the blit, apply the fade level */
/* A low-battery warning while the screen is off: 1 = deferred (shown on wake). */
int  main_idle_defer_battery(void);
