/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* First-boot setup wizard (REQ §28.1, docs/system-maintenance.md §setup):
 * state in settings_setup.c, drawing in settings_setup_draw.c. */
#include <SDL.h>
#include "core/screen.h"

enum { ST_WELCOME = 0, ST_LOOK, ST_WIFI, ST_TIME, ST_CONTROLS, ST_DONE, ST_COUNT };
enum { SU_TIME_ROWS = 4 };   /* time zone, date, time, 24-hour clock; row 4 = next */

typedef struct {
    int step;
    int sel;        /* focus inside the step: layout card, key, or time row */
    int swap;       /* controls: 1 = bottom button confirms (a / b swapped) */
} setup_state_t;

const setup_state_t *setup_state(void);
int  setup_wifi_ok(void);   /* pocket-net present and an adapter (the wi-fi step can do something) */
void setup_draw_dots(app_ctx_t *ctx, SDL_Renderer *r, const setup_state_t *s);   /* the new look, settings_setup_dots.c */
void setup_look_draw(app_ctx_t *ctx, SDL_Renderer *r, const setup_state_t *s, int top, int bot, int left);   /* settings_setup_look.c */
void setup_look_free(void);
void setup_draw_step(app_ctx_t *ctx, SDL_Renderer *r, const setup_state_t *s);
