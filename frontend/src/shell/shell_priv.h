/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* Private shell state shared by shell.c (navigation, dispatch) and
 * shell_chrome.c (top band, hint bar, quick sheet). Not for domains. */

#include "shell/shell.h"
#include "core/osd.h"
#include "core/osk.h"

#define SHELL_STACK_MAX 8

struct app_ctx {
    font_ctx_t            *font;
    int                    theme_idx;
    domain_id_t            current;
    domain_id_t            stack[SHELL_STACK_MAX];
    int                    sp;
    int                    fullscreen;
    int                    quick_open;
    int                    quick_sel;   /* Control Center focus: cc_item_t (control_center.c) */
    int                    brightness;
    osd_state_t            osd;
    toast_state_t          toast;
    const screen_vtable_t *screens[DOMAIN_COUNT];
    int                    prerender;  /* Home is drawn for the boot hand-over, not for the screen: nothing may open */
    Uint32                 last_input_ms;   /* last user action (toast feedback vs unsolicited) */
    int                    notif_open;      /* Control Center: notification list (shell_notify.c) */
    int                    notif_sel;
};

void shell_render_topbar(app_ctx_t *ctx, SDL_Renderer *r);
void shell_render_wallpaper(app_ctx_t *ctx, SDL_Renderer *r, int dim);
void shell_wall_shutdown(void);
/* Home top-bar brand: mark rect and wordmark rect (shell_chrome.c; boot hand-over target). */
void shell_brand_geom(SDL_Rect *mark, SDL_Rect *word);
void shell_render_hintbar(app_ctx_t *ctx, SDL_Renderer *r);
int  shell_has_hintbar(const app_ctx_t *ctx);
void shell_repaint_hintbar(app_ctx_t *ctx, SDL_Renderer *r);   /* over a kept frame that already has a bar */
void shell_render_quick_sheet(app_ctx_t *ctx, SDL_Renderer *r);
/* cc_draw.c / cc_backdrop.c: Control Center frames from kept pixels. */
int      cc_anim_state(float *p, int *dy);   /* 0 closed, 1 opening / closing, 2 at rest */
void     cc_panel_draw(app_ctx_t *ctx, SDL_Renderer *r);
SDL_Rect cc_panel_rect(void);
int      cc_backdrop_draw(app_ctx_t *ctx, SDL_Renderer *r);   /* the veiled screen beneath, kept; 1 = drawn */
int      cc_backdrop_used(void);
int      cc_backdrop_panel_kept(void);   /* at rest: the kept backdrop holds the empty panel */
int      cc_backdrop_slide(app_ctx_t *ctx, SDL_Renderer *r, int dy);
void     cc_backdrop_keep(app_ctx_t *ctx, SDL_Renderer *r);
void     cc_backdrop_keep_clean(app_ctx_t *ctx, SDL_Renderer *r);
void     cc_backdrop_keep_panel(app_ctx_t *ctx, SDL_Renderer *r, int dy);
void     cc_backdrop_anim_start(void);
/* Partial frame (shell_partial.c): when only the screen changed, inside the
 * rect its vtable damage() gives, redraw that rect on the retained software
 * frame and return 1; else 0 (draw the full frame). `moving` = a push or
 * entry runs. */
int  shell_partial_frame(app_ctx_t *ctx, SDL_Renderer *r, int moving);
void shell_damage_reset(void);   /* each frame: whole frame until a partial rect is drawn */
void shell_damage_set(const SDL_Rect *q, int n);   /* this frame drew only these */
void shell_damage_none(void);
int  shell_full_frames(void);   /* POCKETOS_FULL_FRAMES: every frame whole */    /* a skipped frame: nothing new to blit */
/* One page after another, and the hint bar (shell_page.c). */
float shell_turn(app_ctx_t *ctx);
void  shell_turn_shift(SDL_Renderer *r, float p);
void  shell_turn_veil(SDL_Renderer *r, const theme_t *th, float p, int top, int bot);
int   shell_page_frame(app_ctx_t *ctx, SDL_Renderer *r);
void  shell_bar(app_ctx_t *ctx, SDL_Renderer *r, int kept);
void  shell_render_overlays(app_ctx_t *ctx, SDL_Renderer *r);   /* shell.c: everything drawn over the page */
void shell_save_prefs(const app_ctx_t *ctx);
void shell_save_levels(const app_ctx_t *ctx);   /* the volume and brightness keys: never waits for the card */
void shell_do_sleep(app_ctx_t *ctx);
/* Incognito (per session, off at boot): CC toggle; after a sleep it ends the session:
 * stops media and the game, goes Home and turns incognito off. */
void shell_incognito_toggle(app_ctx_t *ctx);
void shell_incognito_after_wake(app_ctx_t *ctx);

/* Restart / power off with a visible "restarting…" screen (shell_power.c). */
enum { SHELL_POWER_NONE = 0, SHELL_POWER_RESTART, SHELL_POWER_OFF };
void shell_power_request(app_ctx_t *ctx, int kind);
int  shell_power_pending(void);
void shell_power_render(app_ctx_t *ctx, SDL_Renderer *r);

/* First-boot "set date & time" prompt over Home (clock_prompt.c). */
void clock_prompt_frame(app_ctx_t *ctx);   /* each rendered frame: show / auto-dismiss */
int  clock_prompt_open(void);
void clock_prompt_action(app_ctx_t *ctx, input_action_t act);
void clock_prompt_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *clock_prompt_hint(void);
void clock_prompt_skip(void);              /* the setup wizard covers the clock this boot */

/* Once-per-boot checks: setup wizard, update result, low space (first_boot.c). */
void first_boot_frame(app_ctx_t *ctx);

/* Game art job in the chrome (shell_art.c): tick + toasts, top-bar mark (returns
 * the width used, 0 when hidden), Control Center row. */
void shell_art_tick(app_ctx_t *ctx);
int  shell_art_mark(app_ctx_t *ctx, SDL_Renderer *r, int rx);
int  shell_art_cc_visible(void);
void shell_art_cc_draw(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect q, int focused);
void shell_art_cc_activate(app_ctx_t *ctx);

/* HOME key + side switch (shell_keys.c) and the app switcher (switcher.c). */
void keys_tick(app_ctx_t *ctx);                       /* shell_tick: hold timing, side switch */
void keys_home(app_ctx_t *ctx, input_action_t act);   /* ACT_HOME / ACT_HOME_LONG */
int  keys_filter(app_ctx_t *ctx, input_action_t act); /* 1 = swallowed by "lock buttons" */
int  keys_animating(void);                            /* HOME down, hold not resolved */
int  keys_buttons_locked(void);                       /* main_idle.c: no wake, no action */
int  keys_topbar(app_ctx_t *ctx, SDL_Renderer *r, int rx);   /* status glyphs; returns the width */
void switcher_note(const app_ctx_t *ctx);             /* every loop: app on top -> recent list */
int  switcher_show(app_ctx_t *ctx);                   /* 0 = no other app to list */
int  switcher_open(void);
void switcher_close(void);
void switcher_action(app_ctx_t *ctx, input_action_t act);
void switcher_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *switcher_hint(void);
/* Power dialog: power button held (power_menu.c). */
int  pmenu_open(void);
void pmenu_show(app_ctx_t *ctx);                      /* pauses a game / video, focus on cancel */
void pmenu_card(app_ctx_t *ctx);   /* "this card can't be read" (first_boot.c) */
void pmenu_confirm(app_ctx_t *ctx, int kind);         /* Control Center: SHELL_POWER_RESTART / _OFF, cancel + that key */
void pmenu_close(void);
void pmenu_action(app_ctx_t *ctx, input_action_t act);
void pmenu_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *pmenu_hint(void);

/* Control Center items (docs/ux/03-system-flows-and-states.md §2). Left column,
 * top to bottom; the right column is the media card (domains/media/media_card.c),
 * run by its own buttons and never focused:
 *   volume
 *   brightness
 *   wi-fi          | bluetooth
 *   do not disturb | sleep timer
 *   settings       [ | game art, only while a job exists (shell_art.c) ]
 * Layout and input: control_center.c; drawing: cc_draw.c. */
typedef enum {
    CC_VOL = 0, CC_BRIGHT, CC_WIFI, CC_BT, CC_DND, CC_TIMER, CC_SETTINGS, CC_ART,
    CC_MODE,                            /* dark / light: only in the new look (cc_dots.c) */
    CC_SHOWN,
    CC_RESTART = CC_SHOWN, CC_POWER,   /* not in the panel: only names for power_menu.c pmenu_confirm() */
    CC_COUNT
} cc_item_t;
/* Modern panel box (console: cc_panel_rect). */
#define CC_PX 60
#define CC_PY 82
#define CC_PW 904
#define CC_PH 612
SDL_Rect cc_rect(int it);      /* w 0 = not shown */
SDL_Rect cc_col_rect(int right);   /* the left / right column under the header */
void     cc_draw_all(app_ctx_t *ctx, SDL_Renderer *r);
int      cc_list_open(void);    /* the music list (Y) has the left column */
void     cc_list_close(void);
int      cc_back(app_ctx_t *ctx);   /* B: 1 = it stepped back inside the panel, 0 = close the panel */
/* shell_music.c: the music keys that work on every screen (ACT_PLAY_PAUSE,
 * ACT_GK_MPLAY / MPREV / MNEXT): 1 = handled. */
int      shell_music_key(app_ctx_t *ctx, input_action_t act);
/* Open / close slide (cc_draw.c): B and MENU close with a short slide down. */
void     cc_open_anim(void);
void     cc_close_anim(void);
int      cc_close_animating(void);

/* Control Center (control_center.c). */
void cc_open(app_ctx_t *ctx);
void cc_action(app_ctx_t *ctx, input_action_t act);
/* Volume step (keys, the Control Center slider): silent (mute) ends first, then
 * the level moves from where it was kept. */
const char *cc_volume_step(app_ctx_t *ctx, int delta);   /* NULL, or why it still can't be heard */
int  keys_switch_mutes(void);                         /* the side switch stands on a function that silences the speaker */
const char *keys_muted_note(void);                    /* the line under the volume bar while it does */
const char *cc_hint(const app_ctx_t *ctx);   /* hint bar while the Control Center is open */

/* Screenshots (screenshot.c): capture this or the next frame, PNG off-thread. */
void shot_request(app_ctx_t *ctx);
void shot_frame(app_ctx_t *ctx, SDL_Renderer *r);   /* shell_render, before OSD / toasts */
void shot_tick(app_ctx_t *ctx);                     /* worker result -> toast */
int  shot_busy(void);

/* Display off, sleep timer, power-key policy (shell_power.c). */
void shell_display_off(app_ctx_t *ctx);
void shell_power_key(app_ctx_t *ctx);        /* ACT_SLEEP: lock, then sleep or display off (prefs) */
void shell_sleep_request(app_ctx_t *ctx);     /* power dialog > sleep: lock, then suspend */
int  shell_sleep_pending(void);              /* lock frame shown, suspend on the next tick */
void shell_sleep_frame(void);                /* render_frame: the lock screen was drawn */
void sleep_timer_cycle(app_ctx_t *ctx);      /* off -> 15 -> 30 -> 60 -> 90 -> off */
int  sleep_timer_left_s(void);               /* -1 = off */
void sleep_timer_label(char *out, size_t cap);   /* "off", "24 min" */

/* Notifications + do not disturb (shell_notify.c). */
int  notify_filter(app_ctx_t *ctx, const char *msg, int is_error);   /* 1 = show the toast */
void notify_toggle_dnd(app_ctx_t *ctx);
int  notify_count(void);
void notify_action(app_ctx_t *ctx, input_action_t act);
void notify_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *notify_hint(void);

/* Lock screen + passcode (lock_screen.c, lock_draw.c, lock_pad.c). */
void lock_engage(app_ctx_t *ctx);
void lock_dispatch(app_ctx_t *ctx, input_action_t act);   /* every action while locked */
int  lock_setup_open(void);                 /* passcode set / change / remove pad over a screen */
void lock_setup_action(app_ctx_t *ctx, input_action_t act);
void lock_frame(app_ctx_t *ctx);            /* each loop: hold timer, auto dark, setup request */
int  lock_animating(void);                  /* hold progress running: full frame rate */
const char *lock_hint(void);
void lock_render(app_ctx_t *ctx, SDL_Renderer *r);        /* full screen, locked */
void lock_setup_render(app_ctx_t *ctx, SDL_Renderer *r);  /* modal pad */
/* lock_screen.c state read by lock_draw.c / lock_pad.c */
enum { LOCK_SU_NONE = 0, LOCK_SU_VERIFY, LOCK_SU_CHOOSE, LOCK_SU_NEW, LOCK_SU_CONFIRM };
int         lock_mode_code(void);     /* passcode entry shown (locked) */
int         lock_setup_step(void);    /* LOCK_SU_*: the settings pad */
int         lock_choose_sel(void);    /* LOCK_SU_CHOOSE: 0 change, 1 remove */
int         lock_entered(void);       /* presses so far */
const char *lock_flash(void);         /* feedback line, NULL when none */
int         lock_cooldown_s(void);    /* > 0: wait after 5 wrong tries */
int         lock_shake_dx(void);      /* wrong code: horizontal offset of the dots */
int         lock_wrong(void);         /* the wrong-code shake is running */
int  lock_frame_same(app_ctx_t *ctx, SDL_Renderer *r, int busy);   /* 1 = skip: nothing changed */
void lock_frame_reset(void);
static inline int shell_bare(const app_ctx_t *ctx) { const screen_vtable_t *v = ctx->screens[ctx->current]; return osk_is_page() || (v && v->bare && v->bare(ctx)); }   /* no top band */
int  lock_theme_idx(const app_ctx_t *ctx);   /* the lock's palette: the theme if dark, else Onyx */
/* Passcode dots + the settings pad (lock_pad.c). */
void lock_code_entry(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th);
void lock_dots(SDL_Renderer *r, const theme_t *th, int cx, int cy);
void lock_center_hints(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th, int cy, const char *const *keys,
                       const char *const *labels, int n);
/* Now-playing card + transport keys on the lock screen (lock_music.c). */
int  lock_music_on(void);                   /* a song is current (not a video): card + L1 / A / R1 */
const char *lock_music_step(int d);         /* L1 / R1: prev / next; a feedback line or NULL */
void lock_music_draw(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th, int y);   /* card + key row */
int  lock_music_h(void);                    /* height lock_music_draw uses */
void lock_music_shutdown(void);             /* cached cover, before the renderer goes */
/* Wallpaper: the lock's texture and the crop / preview editor (lock_wall.c). */
int  lock_wall_draw(SDL_Renderer *r);       /* 1 = the wallpaper covers the frame (read on first use) */
void lock_wall_free(void);                  /* unlock: the texture goes */
void lock_wall_edit_frame(void);            /* each loop: takes a wall_edit_request */
int  lock_wall_edit_open(void);
int  lock_wall_edit_busy(void);             /* "opening": one more frame, then the decode */
void lock_wall_edit_close(void);
void lock_wall_edit_action(app_ctx_t *ctx, input_action_t act);
void lock_wall_edit_render(app_ctx_t *ctx, SDL_Renderer *r);
void lock_wall_shutdown(void);
void lock_preview_draw(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th);   /* status line, clock, date */
