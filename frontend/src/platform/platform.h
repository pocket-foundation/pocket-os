/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The hardware under the UI: the only calls that know how a chip family or a chip does something.
 * Facts that differ per handheld (paths, screen size, addresses) are DEV_* in device.h, made from
 * devices/<device>/device.conf. Implementations: platform/<SOC_FAMILY>/ and platform/<SOC>/, chosen by
 * frontend/Makefile. Callers use core/sys_hw.h; the policy (levels, mute rules, timing) lives there.
 * Every call is safe off the handheld: it fails or does nothing. */

#include "device.h"

#define PLAT_FB "/dev/fb0"

/* ---- Display (platform/<family>/display.c) ---- */
void plat_lcd_level(int raw);        /* backlight 0..255, 0 = dark */
int  plat_lcd_curve(int top, int gamma);   /* a darker picture without the backlight: white at top %, gamma x 100; 100, 100 = as it is; -1 = this display can't */
void plat_fb_blank(int blank);       /* the UI's layer off / on */
void plat_lcd_output_off(void);      /* display engine and panel; blocks about 1 s */
void plat_lcd_output_on(void);       /* the same back on; nothing when it is on already */
int  plat_lcd_output_is_on(void);    /* 1 on, 0 off, -1 not known */
int  plat_lcd_level_now(void);       /* backlight as the driver has it, -1 not known */
int  plat_fb_page(unsigned int **px, long *n);   /* a copy (free it) of the page on screen; returns bits per pixel, 0 not known */
int  plat_fb_dmabuf(void);           /* the framebuffer as a dma-buf fd, -1 = not possible */

/* ---- Sound (platform/<soc>/codec.c) ---- */
void plat_amp(int on);               /* speaker amplifier */
int  plat_amp_is_on(void);           /* 1, 0, -1 not known */
int  plat_codec_step(int pct);       /* the codec's step for a volume of 0..100 %, to compare and to set */
void plat_codec_set(int step);
void plat_codec_speaker(int on);

/* ---- Sticks (platform/<family>/stick_i2c.c) ---- */
int  plat_stick_open(void);          /* fd or -1 */
int  plat_stick_read(int fd, int right, int *x, int *y);   /* raw values, 0 = ok */

/* ---- Lights (platform/<soc>/leds.c) ---- after leds_test(1), core/leds.h */
enum { PLAT_LED_L = 0, PLAT_LED_R, PLAT_LED_F1, PLAT_LED_F2, PLAT_LED_SHL, PLAT_LED_SHR, PLAT_LEDS };   /* rings, keys, shoulders */
void plat_leds_frame(const unsigned rgb[PLAT_LEDS]);
