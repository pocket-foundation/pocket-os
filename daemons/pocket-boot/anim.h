/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Boot animation state as a pure function of time (docs/ux/boot-animation.md,
 * reference: state() in docs/pocketos-boot-animation-mock.html). Colours are
 * 0xRRGGBB. Everything sits on the flat Onyx canvas: "opacity" is a lerp to bg. */
#include <stdint.h>

/* Onyx tokens (frontend/src/core/theme.h). The boot is always Onyx. */
#define C_BG         0x18181Au
#define C_SURFACE_2  0x414143u
#define C_TRACK      0x3E3E40u
#define C_TEXT       0xD2D2CEu
#define C_MUTED      0x9A9A97u
/* The logo's coral "OS" (frontend/assets/logo, scripts/make-logo-assets.py). */
#define C_BRAND_OS   0xFD624Bu

/* Timeline (ms). */
#define T_LOOP   2800.0
#define STEP_MS  400.0
#define X1_MS    360.0

typedef struct {
    float    sub;            /* sub-line opacity 0..1 */
    float    wm;             /* wordmark opacity 0..1 */
    uint32_t os;             /* "OS" colour */
    float    mark;           /* mark brightness 0..1 (lerp to bg); 1 = the plate */
    uint32_t step_c[4];
    float    step_s[4];
    int      done;           /* X1 finished: end frame E1 */
} boot_state_t;

/* vt: visual time (ms) since the first animated frame; xs: exit start (ms) or < 0. */
void boot_state(double vt, double xs, boot_state_t *s);
/* Exit start for a ready request at visual time vt: the next step boundary >= T_LOOP. */
double boot_exit_start(double vt);
uint32_t mix_rgb(uint32_t a, uint32_t b, double p);
