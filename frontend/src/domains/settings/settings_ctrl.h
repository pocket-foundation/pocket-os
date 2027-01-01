/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* Settings panels of buttons and look (docs/ux/03-system-flows-and-states.md
 * §1): calibrate sticks, button mapping, shortcuts, light colours, wallpaper. Each is a modal panel over the
 * settings pane, like the date / time editor. Files: settings_ctrl.c (routing
 * + shared row drawing), settings_sticks.c, settings_remap.c,
 * settings_hotkeys.c; configuration in ctrl_conf.c. */

#include <SDL.h>
#include "core/screen.h"
#include "domains/settings/settings_ui.h"

enum { CTRL_NONE = 0, CTRL_STICKS, CTRL_REMAP, CTRL_HOTKEYS, CTRL_LIGHTS, CTRL_WALL, CTRL_CHECK };   /* lights, wall: pickers in look; check: "Check the controls" (settings_check.h) */

void        settings_ctrl_open(int which);
int         settings_ctrl_is_open(void);
void        settings_ctrl_on_action(app_ctx_t *ctx, input_action_t act);
void        settings_ctrl_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *settings_ctrl_hint(void);
int         settings_ctrl_animating(void);   /* keep-or-revert countdown: keep redrawing */
int         settings_ctrl_frame_ms(void);    /* live stick view: 33 (wake + frame cap at 30 fps), else 0 */
int         settings_ctrl_damage(app_ctx_t *ctx, SDL_Rect *out);   /* screen_vtable_t.damage */
void        settings_ctrl_tick(app_ctx_t *ctx, int visible);   /* each round of the main loop; visible: the screen is lit and nothing lies over it */
const char *settings_ctrl_summary(int which); /* value shown on the settings row */
int         settings_ctrl_changed(int which); /* 1 = not as it came (sticks, mapping, shortcuts) */
const char *settings_ctrl_crumb(void);        /* a panel that fills the screen: its name in the top bar, else NULL */

/* ---- shared by the panels ---- */
/* PNL_X / PNL_Y / PNL_W / PNL_H / PNL_LIST_Y / PNL_PITCH / PNL_ROW_H / PNL_ROWS
 * and the panel type sizes: settings_ui.h (runtime, per interface). */

/* Panel box + title + muted right-hand note. */
void ctrl_panel(app_ctx_t *ctx, SDL_Renderer *r, const char *title, const char *note);
/* One list row at slot (0..PNL_ROWS-1): label, sub-line and a right-hand
 * value. value_kind: 0 text with left/right arrows when focused, 1 toggle
 * (on = toggle_on), 2 action (chevron), 3 read-only text. value_ink 0 = text, 1 = danger. */
typedef struct {
    const char *label, *sub, *value;
    int kind, toggle_on, danger;
} ctrl_row_t;
void ctrl_row(app_ctx_t *ctx, SDL_Renderer *r, int slot, const ctrl_row_t *row, int focused);
void ctrl_row_at(app_ctx_t *ctx, SDL_Renderer *r, int y, const ctrl_row_t *row, int focused);   /* any y */
void ctrl_row_h(app_ctx_t *ctx, SDL_Renderer *r, int y, int h, const ctrl_row_t *row, int focused); /* any height */
/* Long line under the list (help or a conflict). */
void ctrl_footer(app_ctx_t *ctx, SDL_Renderer *r, const char *text, int danger);

/* settings_sticks.c */
void        sticks_open(void);
int         sticks_on_action(app_ctx_t *ctx, input_action_t act);   /* 0 = closed */
void        sticks_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *sticks_hint(void);

/* settings_remap.c */
void        remap_open(void);
int         remap_on_action(app_ctx_t *ctx, input_action_t act);
void        remap_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *remap_hint(void);
int         remap_counting(void);   /* "keep this layout?" countdown running */
void        remap_tick(app_ctx_t *ctx);

/* settings_lights.c (look > light colours template picker, routed here like the panels above) */
void        lights_open(void);
int         lights_on_action(app_ctx_t *ctx, input_action_t act);
void        lights_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *lights_hint(void);

/* settings_wall.c (look > wallpaper: the picker) */
void        wallp_open(void);
int         wallp_on_action(app_ctx_t *ctx, input_action_t act);
void        wallp_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *wallp_hint(void);

/* settings_hotkeys.c */
void        hotkeys_open(void);
void        hotkeys_start(void);   /* at the start of the UI: which F keys are taken */
int         hotkeys_on_action(app_ctx_t *ctx, input_action_t act);
void        hotkeys_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *hotkeys_hint(void);
