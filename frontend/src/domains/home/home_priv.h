/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Home domain internals shared by home_screen.c (state + input),
 * home_main.c (Keybed main layout) and home_recent*.c (recent activity). */
#include "core/screen.h"
#include "core/recents.h"

enum { HOME_ZONE_KEYS = 0, HOME_ZONE_DISPLAY = 1, HOME_ZONE_CONTINUE = 2 };
/* App keys in display order, the same in both interfaces (the games
 * played last, then the apps). Recent activity (Y) and search (X) have no tile: the hint bar names their keys. */
enum { HOME_KEY_RECENTS = 0, HOME_KEY_GAMES, HOME_KEY_MUSIC, HOME_KEY_VIDEO, HOME_KEY_PHOTOS, HOME_KEY_READER, HOME_KEY_FILES,
       HOME_KEY_SETTINGS, HOME_KEY_COUNT };

extern int g_home_zone;  /* HOME_ZONE_* */
extern int g_home_key;   /* HOME_KEY_*, remembered across zone changes */

/* The item the Continue row resumes: the newest item with a real resume point
 * (*resumable = 1), else the newest entertainment item (*resumable = 0). NULL when empty. */
const recent_item_t *home_continue_item(int *resumable);
/* A cover texture (recents_art, letterboxed 228:190) fitted into a sz px square. */
void home_draw_art(SDL_Renderer *r, SDL_Texture *art, int x, int y, int sz);
void home_render_main(app_ctx_t *ctx, SDL_Renderer *r);
/* home_screen.c: open app key k (HOME_KEY_*) / the player. */
void home_activate_key(app_ctx_t *ctx, int k);
void home_open_player(app_ctx_t *ctx);
/* home_console.c: the console ui layout (continue card, now-playing strip,
 * app tiles) and its d-pad moves. Returns 1 when the action was used. */
void home_render_console(app_ctx_t *ctx, SDL_Renderer *r);
int  home_console_action(app_ctx_t *ctx, input_action_t act);
/* home_console_hero.c: the now-playing hero card, its keys (prev, play,
 * next, stop, open; g_home_hbtn = the focused one) and the cover lean. */
#define HOME_HB_COUNT 5
extern int g_home_hbtn;
void  home_hero_press(app_ctx_t *ctx, int b);
void  home_draw_hero(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, int w, int h, int foc);
float home_lean(int foc, float *scale);
/* Home's damage() (core/screen.h): the tile row while only its focus moves. */
int   home_console_damage(app_ctx_t *ctx, SDL_Rect *out);
void  home_console_forget(void);   /* something else was drawn: no damage until the next console frame */
/* Home was entered: the greeting re-reads the hour on its next frame. */
void home_console_enter(void);

/* home_recent*.c: the recent activity view (Y on Home, the recent key). */
extern int  hr_active;
void        home_recent_open(void);
void        home_recent_on_action(app_ctx_t *ctx, input_action_t act);
void        home_recent_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *home_recent_hint(void);
void        home_recent_refresh(void);           /* re-stat: resume points, missing files */
int         home_item_flags(int idx);            /* HR_RESUME | HR_GONE for recents_list()[idx] */
void        home_open_item(app_ctx_t *ctx, const recent_item_t *it);
