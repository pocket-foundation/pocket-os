/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* What a PortMaster port needs from the UI, which is not running then: pocket-inputd answers volume, brightness, the
 * side switch, the power button and a low battery (daemons/pocket-inputd/port_*.c). Before the port the UI leaves
 * <run>/volume, <run>/port-side (what the switch means), the lights' settings and pictures of its own bar and lines in
 * <run>/bars; afterwards it takes over what is in <run>/port-levels and saves it. */
#include "core/font.h"
#include "core/sys_hw.h"
#include "core/theme.h"

#include <SDL.h>

typedef struct {
    int vol, bright;
    const char *side[2];   /* what the side switch says when it is moved: off, on; NULL = it does nothing */
    const char *by_switch; /* the line under the volume bar while the switch silences the speaker; NULL = it never does */
    int muted_by_switch;   /* it does now */
    int side_fn, side_invert, cpu;   /* from the settings */
} port_give_t;

/* r draws on surf (ARGB). */
void port_levels_give(SDL_Renderer *r, SDL_Surface *surf, font_ctx_t *f, const theme_t *th, const port_give_t *g);
int  port_levels_take(sys_prefs_t *p);   /* 1 = a port changed something: it is in p now */
