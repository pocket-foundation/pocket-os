/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The shell's own pages in the new look (ui_dots()): lock_dots.c the lock screen and its code, cc_dots.c the Control
 * Center, panels_dots.c the power dialog, the last apps, the clock question and "Restarting". Each is one branch at the
 * top of the old drawing; state and keys stay there. */
#include "shell/shell_priv.h"
#include "core/dkit.h"

/* The time with the orange colon; x = left edge, returns its width. */
int  dots_clock(SDL_Renderer *r, int id, int x, int y, float p, SDL_Color c);   /* id: MV_D_CC_H, MV_D_LOCK_H (core/moves.h) */
int  dots_clock_w(float p);
void dots_date(char *out, size_t cap);   /* "Thursday 31 December" */

void lock_dots_ink(theme_t *t);          /* light mode: words on a picture are pale there too */
void lock_dots_render(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th, const theme_t *card, int wall);
void lock_dots_preview(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th);   /* over a wallpaper being chosen */
void lock_dots_setup(app_ctx_t *ctx, SDL_Renderer *r);
SDL_Texture *lock_music_cover(SDL_Renderer *r, int sz);                       /* lock_music.c */

SDL_Rect cc_dots_rect(int it);
int      cc_dots_move(int sel, int dr, int dc);
void     cc_dots_draw(app_ctx_t *ctx, SDL_Renderer *r);          /* everything but the media card */
void     cc_dots_notes(app_ctx_t *ctx, SDL_Renderer *r);
/* shell_notify.c: note i of notify_count(). */
const char *notify_at(int i, char *when, size_t cap, int *err, int *quiet);

typedef struct { const char *label, *pic; int danger; } pm_key_t;
void pmenu_dots(app_ctx_t *ctx, SDL_Renderer *r, const char *title, const char *body, const pm_key_t *keys, int n, int sel, int foot);
void switcher_dots(app_ctx_t *ctx, SDL_Renderer *r);
int  switcher_row(int i, const char **name, char *sub, size_t cap, int *sel);   /* switcher.c: which app, -1 = no more */
void clock_prompt_dots(app_ctx_t *ctx, SDL_Renderer *r, const char *const *label, int first, int n, int sel);
void shell_power_dots(app_ctx_t *ctx, SDL_Renderer *r, const char *word, const char *sub);
