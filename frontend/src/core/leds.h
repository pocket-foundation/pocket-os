/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* RGB LED colour templates (settings > look > lights, docs/ux/customization.md).
 * The user picks a template, never a colour per LED. core/leds.c turns the saved
 * choice (prefs led_*) into .pocketos/leds.conf and runs
 * /usr/libexec/pocketos/pocket-led, which programs the kernel led_anim driver
 * (animations run in the kernel; nothing here loops or polls). Without the
 * helper (desktop, snapshots) only the setting is stored. */

#include <SDL.h>

enum { LED_ZONE_L = 0, LED_ZONE_R, LED_ZONE_F1, LED_ZONE_F2, LED_ZONE_M, LED_ZONES };

typedef struct {
    const char *name;            /* shown label */
    const char *sub;             /* one-line mood, picker sub-line */
    unsigned    rgb[LED_ZONES];  /* logical 0xRRGGBB: left stick, (right stick: no LED on the Brick Pro), F1 key, F2 key, back */
} led_template_t;

#define LED_TPL_THEME 0          /* "standard": follows the ui theme (frost / onyx / smoke) */
int                   leds_template_count(void);
/* Picker order (stored indices never move; "off" is shown last): template at
 * picker position pos, and the position of template idx. */
int                   leds_template_at(int pos);
int                   leds_template_pos(int idx);
const led_template_t *leds_template(int idx);
/* Colours actually shown for template idx (resolves "standard"). */
void                  leds_template_rgb(int idx, int theme_idx, unsigned out[LED_ZONES]);
int                   leds_template_is_off(int idx);

/* Low battery lights choices (prefs led_lowbatt). */
#define LED_LOWBATT_COUNT 6
const char *leds_lowbatt_label(int idx);

/* Re-resolve prefs into leds.conf and apply now (after a settings change). */
void leds_refresh(void);
/* Side switch "lights": dark = every LED off as if the template were "off",
 * except a red / amber low-battery warning (prefs led_lowbatt 1..3), which
 * still shows (pocket-led checks the battery first). Not saved. */
void leds_set_dark(int on);
int  leds_dark(void);
/* Turbo in a game: the light of F1 (1) or F2 (2) blinks in its own colour, 0 = steady again. With the
 * lights off (setting or side switch) that key alone blinks, in yellow (the owner, 2026-12-31); dark with the screen off. */
void leds_blink(int fkey);
/* "Check the controls" has the lights: all dark, then plat_leds_frame() (platform.h) writes them. 0 = as set again. */
void leds_test(int on);
/* Live preview of template idx in the picker (not saved); leds_refresh() restores. */
void leds_preview(int idx);
/* For a port, where pocket-inputd runs pocket-led: the same settings as two files in dir, leds-lit.conf and
 * leds-dark.conf (the side switch, daemons/pocket-inputd/port_side.c). */
void leds_port_give(const char *dir);
/* Once per frame from main_idle.c: acts only on edges (screen on/off, battery
 * low / critical / ok from the cached 5-second sample, theme change for
 * "standard") and reaps the helper. */
void leds_frame(int screen_off);
/* Around suspend (core/sys_power.c): dark while asleep, restored on wake. */
void leds_sleep(int asleep);
