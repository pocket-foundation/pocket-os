/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include "core/font.h"
#include "core/theme.h"

typedef enum {
    OSD_NONE = 0,
    OSD_VOLUME,
    OSD_BRIGHTNESS,
} osd_kind_t;

typedef struct {
    osd_kind_t kind;
    int        value;    /* vol: 0..max_vol, bright: 10..100 */
    int        max_val;  /* vol: mx->max_vol (100..150), bright: 100 */
    Uint32     until_ms; /* SDL_GetTicks() + 1600u */
    const char *note;    /* vol: why it can't be heard, a line under the bar (a literal), or NULL */
} osd_state_t;

typedef struct {
    char   msg[128];
    int    is_error;
    Uint32 until_ms;
    Uint32 nudge_ms;   /* another message took the place of one on show: when */
    Uint32 start_ms;   /* fade + drop in (MO_TOAST), fade out over the last MO_TOAST ms */
} toast_state_t;

int       osd_is_active(const osd_state_t *osd);
void      osd_show_volume(osd_state_t *osd, int vol, int max_vol, const char *note);
void      osd_show_brightness(osd_state_t *osd, int pct);
/* Just under the top band, so the title, crumb and brand stay readable;
 * console ui goes back onto the band while a toast holds that spot
 * (toast_up). Both stay inside the in-game HUD band (SHELL_HUD_H). */
void      osd_render(const osd_state_t *osd, SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int toast_up);
void      toast_show(toast_state_t *t, const char *msg, int is_error);
int       toast_is_active(const toast_state_t *t);
#define TOAST_BAR_MS   200   /* in place of the hint bar: the bar goes down, the label comes up, and back */
#define TOAST_NUDGE_MS 120
int       toast_bar_dy(const toast_state_t *t);   /* how far the hint bar is pushed down, 0..HINTBAR_H */
void      toast_render(const toast_state_t *t, SDL_Renderer *r, font_ctx_t *f,
                       const theme_t *th, int osd_active, int on_bar);

/* Shared helpers reused by Quick Settings & topbar */
void      osd_draw_vol_icon(SDL_Renderer *r, int cx, int cy, int vol, SDL_Color col);
void      osd_draw_bright_icon(SDL_Renderer *r, int cx, int cy, int pct, SDL_Color col);
