/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* Settings internals. The rows live in settings_rows.c (what there is: names,
 * order, choices, factory values), their behaviour in settings_data.c, the
 * saved ones in settings_prefs.c. Everything finds a row by its id, never by
 * its name or place, so names and order can change freely. */

#include <SDL.h>
#include "core/motion.h"
#include "core/screen.h"

enum { CAT_LOOK = 0, CAT_SOUND, CAT_NET, CAT_APPS, CAT_BUTTONS, CAT_POWER, CAT_LOCK, CAT_TIME, CAT_SYSTEM, SET_CAT_COUNT };

typedef enum {
    SID_NONE = 0,
    /* look */
    SID_WALLPAPER, SID_BRIGHTNESS, SID_MODE, SID_INTERFACE, SID_TEXT_SIZE, SID_MOTION,
    SID_LIGHTS, SID_LIGHT_BRIGHT, SID_LIGHT_SCREENOFF, SID_LIGHT_LOWBATT,
    /* sound */
    SID_VOLUME, SID_BOOST, SID_UI_SOUNDS, SID_BG_MUSIC, SID_GAME_VOL,
    /* connections */
    SID_WIFI, SID_BT, SID_ADDRESS, SID_SSH, SID_SSH_USER, SID_SSH_PASS, SID_USB,
    /* games & apps */
    SID_RESUME, SID_REWIND, SID_GAME_ART, SID_ACHV, SID_REPEAT, SID_VIDEO_START, SID_VIDEO_OFF,
    SID_BOOK_FONT, SID_BOOK_SIZE, SID_SORT, SID_HIDDEN,
    /* buttons */
    SID_CHECK, SID_SWAP_AB, SID_REMAP, SID_HOTKEYS, SID_PORT_BUTTONS, SID_HOME_SHORT, SID_HOME_LONG, SID_SIDE_FN, SID_SIDE_INVERT, SID_STICKS, SID_DS_PEN,
    /* battery & sleep */
    SID_SCREEN_OFF, SID_CPU, SID_WIFI_PS,
    /* lock & privacy */
    SID_LOCK, SID_PASSCODE, SID_INCOGNITO, SID_CLEAR_HISTORY,
    /* date & time */
    SID_TIME_AUTO, SID_TIME_SYNC, SID_DATE_TIME, SID_TZ, SID_CLOCK,
    /* system */
    SID_UPDATES, SID_AUTO_UPDATE, SID_STORAGE, SID_BACKUP, SID_PREVIOUS, SID_ABOUT, SID_RESET,
    SID_COUNT
} set_id_t;

typedef enum {
    KIND_TOGGLE = 0,  /* off / on */
    KIND_CHOICE,      /* one of opts[]: Left / Right step, A lists them all (settings_choice.c) */
    KIND_LEVEL,       /* a number with a bar */
    KIND_PAGE,        /* A opens a page or runs something */
    KIND_INFO         /* only shows a value */
} setting_kind_t;

typedef struct { const char *label, *note; } set_opt_t;   /* note: one line of meaning in the choice sheet */

#define FAC_NONE (-1)   /* never counted as changed: use, not taste */
#define FAC_PAGE (-2)   /* a page: set_changed() knows, most reset inside */

typedef struct {
    set_id_t       id;
    int            cat;
    const char    *head;     /* heading above this row, NULL = none */
    const char    *label;
    const char    *help;     /* at most two lines, shown for the focused row */
    const char    *words;    /* everyday and older names, for find */
    setting_kind_t kind;
    const set_opt_t *opts;
    int            nopt;
    int            factory;  /* option index, level, 0 / 1, or FAC_* */
    int            value;    /* option index, level, 0 / 1 */
} setting_item_t;

/* settings_rows.c */
extern const char *const g_cat_names[SET_CAT_COUNT];
int             set_row_count(void);
setting_item_t *set_row_at(int i);          /* category order, then the order shown */
setting_item_t *set_row(set_id_t id);
int             set_row_shown(const setting_item_t *it);   /* 0 = not in the look of now */
int             set_cat_rows(int cat);
setting_item_t *set_cat_item(int cat, int n);
int             set_row_place(const setting_item_t *it);   /* n of set_cat_item() */
void            set_rows_publish(void);     /* core/set_index.h: names for find and search */

/* settings_data.c */
void            set_sync(void);   /* refresh live values (brightness, repeat, OTA, net) */
void            set_step(app_ctx_t *ctx, setting_item_t *it, int dir);    /* Left / Right; a page opens on Right */
void            set_press(app_ctx_t *ctx, setting_item_t *it);            /* A on a switch or a page */
void            set_pick(app_ctx_t *ctx, setting_item_t *it, int v);      /* option index, 0 / 1 or level */
void            set_format(const setting_item_t *it, char *out, size_t cap);
int             set_level_max(const setting_item_t *it);
int             set_is_inert(const setting_item_t *it);   /* cannot be used now: muted, the value says why */
const char     *set_help(const setting_item_t *it);       /* live where the row is live */
int             set_changed(const setting_item_t *it);
int             set_can_reset(const setting_item_t *it);  /* changed, and X may put the factory value back */
void            set_factory_word(const setting_item_t *it, char *out, size_t cap);   /* "standard", "on", "100" */
void            set_to_factory(app_ctx_t *ctx, setting_item_t *it);
int             set_changed_in(int cat);                  /* how many; cat < 0 = everywhere */

/* settings_prefs.c: rows saved in settings.conf (core/prefs.h). */
int             set_pref_has(set_id_t id);
int             set_pref_index(set_id_t id);          /* option index of the saved value */
void            set_pref_store(set_id_t id, int v);   /* save option index v, then apply it */

/* settings_time.c: date & time rows (docs/date-time.md). */
const char     *set_time_help(const setting_item_t *it);  /* NULL = use it->help */
int             set_time_format(const setting_item_t *it, char *out, size_t cap);   /* 1 = handled */
int             set_time_open(app_ctx_t *ctx, const setting_item_t *it);            /* 1 = handled */
int             set_time_can_sync(void);
void            set_time_auto_off(void);   /* manual edit: "set by itself" -> off */
void            set_time_auto_apply(int on);   /* prefs bind: on + wi-fi = sync now */

/* settings_time_edit.c: date / time editor and time zone list (a modal panel). */
enum { TE_NONE = 0, TE_DATE, TE_TIME, TE_TZ };
void            settings_time_open(int mode);
int             settings_time_is_open(void);
void            settings_time_on_action(app_ctx_t *ctx, input_action_t act);
void            settings_time_render(app_ctx_t *ctx, SDL_Renderer *r);
const char     *settings_time_hint(void);

/* settings_lights.c (core/leds.h). */
void            set_lights_apply(int v);   /* prefs bind: any of the light rows */
/* Zone swatches of template tpl right-aligned at rx (centre line cy); returns the width. */
int             set_lights_swatches(SDL_Renderer *r, const app_ctx_t *ctx, int tpl, int rx, int cy, int d);

/* settings_side.c: live help of the home button and side switch rows. */
const char     *set_side_help(const setting_item_t *it);   /* NULL = use it->help */

/* settings_choice.c: every choice of a row on a sheet of its own. */
void            settings_choice_open(setting_item_t *it);
int             settings_choice_is_open(void);
void            settings_choice_on_action(app_ctx_t *ctx, input_action_t act);
void            settings_choice_render(app_ctx_t *ctx, SDL_Renderer *r);
const char     *settings_choice_hint(void);

/* settings_find.c: the "what you changed" list and find. */
void            settings_goto(set_id_t id);        /* settings_screen.c: that row in its category */
void            settings_changed_open(void);
void            settings_find_open(void);          /* the keyboard */
int             settings_find_typing(void);
/* Both lists: 0 = B left it, 1 = still here, 2 = a row was opened (settings_goto()). */
int             settings_list_on_action(app_ctx_t *ctx, input_action_t act, int changed);
void            settings_list_render(app_ctx_t *ctx, SDL_Renderer *r, int changed);
const char     *settings_list_hint(int changed);
const char     *settings_find_text(void);

/* settings_view.c: a list of rows with headings and the focused row's help. */
typedef struct {
    const setting_item_t *it;
    const char *head;    /* heading above, NULL = none */
    const char *right;   /* shown instead of the value (find: the category), NULL = the value */
} set_line_t;
typedef struct { int first, sel, n; const void *key; motion_t scroll, focus; } set_list_t;   /* one static per list */
void settings_list_draw(app_ctx_t *ctx, SDL_Renderer *r, set_list_t *ls, const void *key, const set_line_t *lines, int n,
                        int sel, int x, int w, int focused);
void settings_view_render(app_ctx_t *ctx, SDL_Renderer *r, int cat, int row, int home);
int  settings_row_px(void);      /* row height, label, value and help sizes: tests measure with them */
int  settings_label_px(void);
int  settings_value_px(void);
int  settings_help_px(void);
int  settings_help_lines(void);

/* settings_view_con.c: what a row shows (con = its controls at the right edge). */
void set_line_draw(app_ctx_t *ctx, SDL_Renderer *r, const set_line_t *ln, int x, int y, int w, int h, int foc);

/* settings_view_grid.c: the categories, as Console's tiles and Modern's list. */
void settings_grid_render(app_ctx_t *ctx, SDL_Renderer *r, int cat);
void settings_rail_render(app_ctx_t *ctx, SDL_Renderer *r, int cat, int focused);
void set_cat_summary(int cat, char *out, size_t cap);   /* tile state in words */
