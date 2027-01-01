/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include "core/types.h"
#include "core/theme.h"
#include "core/font.h"

typedef struct app_ctx app_ctx_t;

#define SCREEN_DAMAGE_MAX 6   /* rects a screen's damage() may give */

/* Uniform contract every domain screen implements */
typedef struct {
    domain_id_t id;
    const char *name;
    void (*on_enter)(app_ctx_t *ctx, domain_id_t from);
    void (*on_action)(app_ctx_t *ctx, input_action_t act);
    void (*render)(app_ctx_t *ctx, SDL_Renderer *r);
    const char *(*hint_text)(const app_ctx_t *ctx);  /* optional dynamic hint bar */
    const char *(*breadcrumb)(const app_ctx_t *ctx); /* optional dynamic top-bar path */
    int         (*modal_open)(const app_ctx_t *ctx); /* non-zero if modal/OSK blocks global hotkeys */
    const char *(*badge)(const app_ctx_t *ctx);      /* optional muted top-band badge, e.g. "flac 24/96" */
    const char *(*hint_meta)(const app_ctx_t *ctx);  /* optional muted hint-bar right text, e.g. "214 / 412" */
    /* optional: n > 0 + out[0..n-1] (n <= SCREEN_DAMAGE_MAX) when the next
     * frame differs from the last drawn one only inside those rects (a focus
     * move in a row); the shell then redraws only them, one clipped render()
     * per rect, on the retained frame (shell/shell_partial.c). render() must
     * then keep its own clip rects inside the current one, and drawing it
     * twice in a frame must change nothing (no per-call state steps). */
    int         (*damage)(app_ctx_t *ctx, SDL_Rect *out);
    /* optional: shell_back() popped back onto this screen (on_enter is not
     * called then); e.g. a paused game takes the full screen again. */
    void        (*on_return)(app_ctx_t *ctx, domain_id_t from);
    int         (*own_select)(const app_ctx_t *ctx);  /* optional: Select is the page's own button now, not the way to the player */
    int         (*bare)(const app_ctx_t *ctx);        /* optional: the page draws from the top edge, without the top band */
} screen_vtable_t;

/* Navigation helpers provided by shell */
void        shell_goto(app_ctx_t *ctx, domain_id_t target);
void        shell_push(app_ctx_t *ctx, domain_id_t target); /* pushes onto 8-deep back stack */
void        shell_push_music(app_ctx_t *ctx);
void        shell_back(app_ctx_t *ctx);
int         shell_has_return(const app_ctx_t *ctx);
domain_id_t shell_return_target(const app_ctx_t *ctx);
domain_id_t shell_current(const app_ctx_t *ctx);   /* the screen on top (also in shell/shell.h) */
const char *shell_return_name(const app_ctx_t *ctx);
int         shell_is_fullscreen(const app_ctx_t *ctx);
void        shell_set_fullscreen(app_ctx_t *ctx, int fs);
void        shell_toast(app_ctx_t *ctx, const char *msg, int is_error);
void        shell_open_clock(app_ctx_t *ctx);     /* settings › date & time, on the date (shell/clock_prompt.c) */
void        shell_restart(app_ctx_t *ctx);   /* "restarting…" screen, then reboot (shell/first_boot.c) */
/* 1: a backup runs, so "Stop it?" is on screen now; `go` runs if the answer is yes (shell/power_menu.c).
 * 0: nothing would be stopped, just go on. `yes` is the label of that key. */
int         shell_ask_backup(app_ctx_t *ctx, const char *yes, void (*go)(app_ctx_t *ctx));
int         shell_overlay_visible(const app_ctx_t *ctx);  /* toast, volume/brightness OSD or Control Center on screen */
int         shell_overlay_modal(const app_ctx_t *ctx);    /* the same minus the OSD and toasts (those fit the game fast path) */
int         shell_hud_active(const app_ctx_t *ctx);       /* volume/brightness OSD or a toast on screen */
void        shell_render_hud(app_ctx_t *ctx, SDL_Renderer *r);   /* only the OSD and toast (rows 0..SHELL_HUD_H) */
Uint32      shell_hud_stamp(const app_ctx_t *ctx);   /* another number whenever that would look different */
#define SHELL_HUD_H 186   /* OSD y 78..138 (modern), 84..148 or 6..70 (console); toast y 14..70 (modern), 92..181 (console at 130 % text) */
/* Keybed hint chips from "[Key] Label  [Key] Label" (see kb_keychip for the
 * key vocabulary). Chips are 36 px tall and centred on y + 15 (y is the legacy
 * top of a 30 px chip: the hint bar passes SCREEN_H - HINTBAR_H + 16). Labels
 * are drawn as sentences in `text`; untagged trailing text in `muted`. Chip
 * size and label px follow the interface (core/ui.h). HINTS_Y is the y that
 * centres them in the hint bar of the current interface. */
#define HINTS_Y (SCREEN_H - HINTBAR_H / 2 - 15)
void        shell_draw_hints(const app_ctx_t *ctx, SDL_Renderer *r,
                             int x, int y, int max_x, const char *hint);
/* For a hint where B leaves the screen: a trailing "[B] Back" reads "[B] Home"
 * when B lands on Home (nothing, or Home, opened this screen), per docs/ux chapter 02. */
const char *shell_hint_home(const app_ctx_t *ctx, const char *hint);
int         shell_b_lands_home(const app_ctx_t *ctx);   /* B from this screen shows Home's main row */

/* Shared context accessors */
const theme_t *app_theme(const app_ctx_t *ctx);
font_ctx_t    *app_font(const app_ctx_t *ctx);
void           app_cycle_theme(app_ctx_t *ctx);
