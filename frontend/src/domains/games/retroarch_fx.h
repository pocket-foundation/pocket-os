/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    RA_SHADER_SHARP = 0,
    RA_SHADER_LCD,
    RA_SHADER_CRT,
    RA_SHADER_DMG,
    RA_SHADER_SOFT,
    RA_SHADER_DOT,    /* handheld screens: retroarch_lcd.h. Saved by number: add at the end only */
    RA_SHADER_RGB,
    RA_SHADER_FINE,
    RA_SHADER_GENTLE,
    RA_SHADER_COUNT
} ra_shader_t;

typedef enum {
    RA_ASPECT_ORIG = 0,
    RA_ASPECT_4_3,
    RA_ASPECT_INT,
    RA_ASPECT_COUNT
} ra_aspect_t;

typedef struct {
    ra_shader_t shader;
    ra_aspect_t aspect;
    int         ff_mult; /* 1 = normal, 2..FF_MAX: set each frame by games_ff.c */
    int         bezel;   /* show the system's bezel when it has one (retroarch_bezel.h) */
    int         green;   /* dot matrix and gentle lcd show a grey picture in green (the first game boy) */
    int         tone;    /* sound filter: RA_TONE_* (retroarch_tone.h) */
    int         high;    /* "High" resolution, for a core that offers it (ra_fx_has_res()) */
} ra_fx_cfg_t;

ra_fx_cfg_t *ra_fx_cfg(void);
void         ra_fx_reset_defaults(void);
const char  *ra_fx_shader_name(ra_shader_t s);
const char  *ra_fx_shader_desc(ra_shader_t s);
const char  *ra_fx_aspect_name(ra_aspect_t a);
const char  *ra_fx_aspect_desc(ra_aspect_t a);

/* What a look asks of a core option left at its default (NULL = nothing). */
const char  *ra_fx_core_opt(const char *key);
int          ra_fx_has_res(void);             /* the running core can draw at the original and at a higher resolution */

/* One source row (row number y) with the effect; soft is a scaler setting, not a pixel effect. */
void ra_fx_row(const uint32_t *src, uint32_t *dst, unsigned w, unsigned y, ra_shader_t s);
void ra_fx_apply_pixels(const uint32_t *src, uint32_t *dst, unsigned w, unsigned h, ra_shader_t s);
SDL_Rect ra_fx_calc_dst(int x, int y, int w, int h, unsigned fb_w, unsigned fb_h,
                        float native_ar, ra_aspect_t aspect);
/* Cheats: domains/games/cheat_store.h (docs/ux/cheats.md). */
