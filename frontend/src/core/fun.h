/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Console ui "a bit more fun" layer (docs/pocketos-v5-fun-mock.html §00).
 * Everything here is console ui only (modern ui / Keybed never calls it, or
 * gets a no-op) and keeps the rules: decoration uses a pale tint of an accent,
 * never its solid fill; the inverse plate stays the one focus; every
 * animation starts from a press, lasts <= 250 ms, ends in a complete state
 * and respects prefs motion (on / reduced / off). Nothing moves when idle.
 *
 *   core/fun_color.c   colour families, flat patterns
 *   core/fun_motion.c  focus plate (sticker cut + confirm pop), lift, toggle
 *                      bounce, staggered entry
 *   core/fun_sticker.c stickers, battery pill, leaning cover, greeting
 *   core/fun_ill.c     illustrated empty states */
#include <SDL.h>
#include "core/font.h"
#include "core/motion.h"
#include "core/theme.h"
#include "core/types.h"

/* ---- colour families (fun_color.c) ----
 * tint = pale tile fill, deep = sticker / icon blob, pat = pattern ink.
 * Derived from the theme like resolve() in the mock and pushed (lighter on a
 * light base, darker on a dark one) until text and muted reach 4.5:1 on the
 * tint and text reaches 4.5:1 on the deep tint. Cached per theme. */
enum { FAM_BLUE = 0, FAM_YELLOW, FAM_GREEN, FAM_RED, FAM_GREY, FAM_COUNT };
typedef struct { SDL_Color tint, deep, pat; } fun_fam_t;
const fun_fam_t *fun_fam(const theme_t *th, int fam);
/* WCAG contrast ratio of two opaque colours (1..21). */
float fun_contrast(SDL_Color a, SDL_Color b);

/* Flat low-contrast patterns: one cached 32 x 32 alpha tile each (expanded
 * once to 128 x 128 so a card is a handful of blits), tinted like a glyph.
 * Drawn over (x, y, w, h); the corners outside the radius-rad card are then
 * repainted in `outside` (the colour under the card). Respects (intersects)
 * the current clip rect. */
enum { PAT_NONE = 0, PAT_GRID, PAT_DOTS, PAT_STRIPES, PAT_RINGS, PAT_COUNT };
void fun_pattern(SDL_Renderer *r, int pat, SDL_Color c, int x, int y, int w, int h, int rad, SDL_Color outside);
void fun_color_shutdown(void);
/* Render into a new target texture cleared to `clear` (restores target,
 * viewport and clip in fun_target_end). NULL when targets are unsupported. */
typedef struct { SDL_Texture *prev; SDL_Rect vp, clip; int had; } fun_target_t;
SDL_Texture *fun_target_begin(SDL_Renderer *r, int w, int h, SDL_Color clear, fun_target_t *sv);
void         fun_target_end(SDL_Renderer *r, const fun_target_t *sv);
/* Family card on the case (bg): tint fill + pattern, baked once into an
 * opaque texture (corners in bg) and copied per frame. */
void fun_card(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h, int rad, int fam, int pat);
/* Baked layer: a static piece of a screen (a whole tile: card, icon, text)
 * drawn once by draw(r, ud) at (0, 0) into an opaque w x h texture cleared
 * to th->bg, cached by (id, w, h, theme), and returned for a plain copy.
 * NULL when render targets are unsupported (draw it live). */
SDL_Texture *fun_baked(SDL_Renderer *r, const theme_t *th, Uint32 id, int w, int h,
                       void (*draw)(SDL_Renderer *r, void *ud), void *ud);

/* ---- focus and motion (fun_motion.c) ---- */
/* Console focus plate: the inverse fill, no stroke; dips to 95 % and springs
 * back when A was pressed on this same plate (confirm pop). */
void fun_plate(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h, int rad);
/* Confirm pop on a focused key: returns the inset to draw the face with.
 * 0 when no pop runs. */
int  fun_key_pop(int x, int y, int w, int h);
/* The shell reports presses (A starts a pop; A / left / right arm the toggle
 * bounce) and screen changes (cancel a pop that would land on the new screen). */
void fun_press(input_action_t act);
void fun_cancel(void);

/* Lift: the focused tile rises 4 px on a spring (MO_LIFT) when focus lands on
 * item `key`; reduced / off = the final pose. Returns the y offset (<= 0) for
 * the focused tile (its plate and its content); 0 in modern ui. One per grid. */
typedef struct { motion_t m; int key; } fun_lift_t;
int  fun_lift(fun_lift_t *l, int key);

/* Toggle bounce: knob position 0..1 (back-out over MO_TOGGLE) and pill swell
 * in px for the toggle at (x, y) whose state is `on`. A flip counts only right
 * after A / left / right. */
float fun_toggle(int x, int y, int on, int *swell);

/* Staggered entry (screen push, tab switch): the first six item bands rise
 * 10 px and fade in from the case colour, MO_STAGGER apart, done by 250 ms.
 * fun_enter_start() is a no-op unless console ui with motion on.
 * fun_enter_dy() = the rise to apply this frame (0 when idle);
 * fun_enter_veil() covers bands still fading, between top and bot. */
void fun_enter_start(void);
int  fun_enter_active(void);
int  fun_enter_dy(void);
void fun_enter_veil(SDL_Renderer *r, const theme_t *th, int top, int bot);
/* Entry from a still (shell/shell.c): a screen whose frame is static (none
 * of its own tweens running) calls fun_enter_static() from render(). Before
 * every screen render the shell calls fun_enter_wants_still(domain): 1 while
 * an entry runs for a screen that has said so before. Then, without a still
 * yet (fun_enter_have_still), it draws the screen unshifted and calls
 * fun_enter_capture (reads the body rows back), and every entry frame calls
 * fun_enter_compose: the shifted, veiled body in one copy, the same pixels
 * as drawing the screen shifted plus fun_enter_veil. Input drops the still
 * (fun_enter_drop); fun_enter_free releases it (also when the entry ends). */
void fun_enter_static(void);
int  fun_enter_wants_still(int dom);
int  fun_enter_have_still(void);
void fun_enter_capture(SDL_Renderer *r, int top, int bot);
void fun_enter_compose(SDL_Renderer *r, const theme_t *th, int dy, int top, int bot);
void fun_enter_drop(void);
void fun_enter_free(void);

/* ---- stickers, battery, cover, greeting (fun_sticker.c) ---- */
/* Sticker: small tinted label (deep tint of `fam`, never blue, text ink),
 * 38 px tall, radius 12, 20 px bold text, tilted `tilt` degrees (-3 / 0 / 3).
 * Rendered once into a small texture (cached by text, family and tilt) and
 * blitted rotated. Returns the width it takes (measure only when r is NULL). */
int  fun_sticker(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, const char *text,
                 int fam, int tilt);
#define FUN_STICKER_H 38
/* Chunky battery pill (76 x 38 + nub) with the number inside, its right edge
 * at rx, centred on cy. Fill: green deep tint, red deep tint under 20 %.
 * Returns the width used. */
int  fun_battery(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int rx, int cy, int pct, int charging);
/* Cover leaning like a sticker: art fitted into sz x sz, rotated `deg` and
 * scaled by `scale` about its centre. */
void fun_cover(SDL_Renderer *r, SDL_Texture *art, int x, int y, int sz, float deg, float scale);
/* Bake that pose now without drawing it (the other lean pose, on a static
 * frame, so the first focus move does not pay for the rotation). */
void fun_cover_warm(SDL_Renderer *r, SDL_Texture *art, int sz, float deg, float scale);
/* Greeting for the hour (0..23): "good morning" ... "good night"; *night = 1
 * for the moon blob. */
const char *fun_greeting(int hour, int *night);
/* Frees the sticker cache (before SDL_DestroyRenderer / on theme change). */
void fun_shutdown(void);

/* ---- illustrations (fun_ill.c) ---- */
/* Original flat drawings in theme tints, no characters. Drawn in a box w wide
 * and w * 170 / 240 tall (wifi: w x w) with its top-left at (x, y). */
enum { ILL_NONE = 0, ILL_MUSIC, ILL_WIFI, ILL_GAMES, ILL_PHOTOS };
void fun_ill(SDL_Renderer *r, const theme_t *th, int kind, int x, int y, int w);
int  fun_ill_h(int kind, int w);
