/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* First-boot setup wizard (REQ §28.1, docs/system-maintenance.md §setup):
 * state in settings_setup.c, drawing in settings_setup_draw.c. */
#include <SDL.h>
#include "core/screen.h"

enum { ST_WELCOME = 0, ST_UI, ST_THEME, ST_WIFI, ST_TIME, ST_CONTROLS, ST_DONE, ST_COUNT };
enum { SU_TIME_ROWS = 4 };   /* time zone, date, time, 24-hour clock; row 4 = next */

typedef struct {
    int step;
    int sel;        /* focus inside the step: interface / theme / layout card, key, or time row */
    int swap;       /* controls: 1 = bottom button confirms (a / b swapped) */
} setup_state_t;

const setup_state_t *setup_state(void);
int  setup_wifi_ok(void);   /* pocket-net present and an adapter (the wi-fi step can do something) */
void setup_draw_step(app_ctx_t *ctx, SDL_Renderer *r, const setup_state_t *s);
