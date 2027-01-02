/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings rows bound to shared prefs (core/prefs.h): settings writes, other
 * domains read prefs_get(). Rows are matched by id; the keys and numbers in
 * settings.conf are older than the names on screen and never change. */
#include "domains/settings/settings_priv.h"
#include "core/idle.h"
#include "core/prefs.h"
#include "core/sfx.h"
#include "core/sys_hw.h"
#include "domains/media/media_session.h"

#include <stddef.h>

static void apply_boost(int v) {
    media_mixer_set_max_vol(100 + 25 * v);   /* clamps master to the new max */
    media_mixer_adjust(0, 0);                 /* re-sends the software gain */
    sys_hw_set_volume(media_mixer_get()->master_vol);
}
static void apply_cpu(int v) { sys_hw_set_cpu_profile(v); }
static void apply_look(int v) { (void)v; set_rows_publish(); }   /* search knows only the rows of this look */
static void apply_sfx(int v) { sfx_set_level(v); }
static void apply_hidden(int v) { (void)v; media_session_cmd("RESCAN"); }   /* pocket-musicd rescans the music library */
static void apply_screen_off(int secs) { idle_set_timeout(secs); }

/* Saved numbers by option index, where they are not 0, 1, 2... */
static const int V_FLIP[]    = {1, 0};              /* serif, 24 hours: shown first, saved as 1 */
static const int V_RESUME[]  = {1, 2, 0};           /* always, ask me, never */
static const int V_SCROFF[]  = {15, 30, 60, 120, 300, 0};   /* seconds, 0 = never */
static const int V_LOWBATT[] = {0, 1, 3, 4, 5};             /* 2 = the old "red steady", the same as 1 */

typedef struct { set_id_t id; size_t off; void (*apply)(int v); const int *vals; int nvals; } pref_bind_t;
#define B(id, field, apply)     {id, offsetof(sys_prefs_t, field), apply, NULL, 0}
#define BV(id, field, apply, v) {id, offsetof(sys_prefs_t, field), apply, v, (int)(sizeof(v) / sizeof((v)[0]))}
static const pref_bind_t BINDS[] = {
    B(SID_INTERFACE, ui_look, apply_look),                 /* read each frame (core/ui.h ui_dots(), core/font.c font_look()) */
    B(SID_MODE, ui_light, NULL),
    B(SID_TEXT_SIZE, ui_text, NULL),
    B(SID_MOTION, ui_motion, NULL),                  /* core/motion.h */
    B(SID_LIGHTS, led_template, set_lights_apply),   /* the picker saves; here for the factory value */
    B(SID_LIGHT_BRIGHT, led_bright, set_lights_apply),
    B(SID_LIGHT_SCREENOFF, led_screenoff, set_lights_apply),
    BV(SID_LIGHT_LOWBATT, led_lowbatt, set_lights_apply, V_LOWBATT),
    B(SID_BOOST, vol_boost, apply_boost),
    B(SID_UI_SOUNDS, ui_sounds, apply_sfx),
    B(SID_BG_MUSIC, bg_music, NULL),
    BV(SID_RESUME, game_resume, NULL, V_RESUME),
    B(SID_REWIND, game_rewind, NULL),                /* read each frame in a game (games_hotkeys.c) */
    B(SID_VIDEO_START, video_resume, NULL),
    B(SID_VIDEO_OFF, video_off, NULL),
    BV(SID_BOOK_FONT, reader_serif, NULL, V_FLIP),
    B(SID_BOOK_SIZE, reader_size, NULL),
    B(SID_SORT, sort_order, NULL),
    B(SID_HIDDEN, show_hidden, apply_hidden),
    B(SID_SWAP_AB, swap_ab, NULL),                   /* read on each press (main_input.c); games never see it */
    B(SID_DS_PEN, duo_pen, NULL),                    /* read while a game runs (games_hotkeys.c) */
    B(SID_PORT_BUTTONS, port_buttons, NULL),         /* read by pocket-port-run at each port launch */
    B(SID_HOME_SHORT, home_short, NULL),             /* read on each press (shell/shell_keys.c) */
    B(SID_HOME_LONG, home_long, NULL),
    B(SID_SIDE_FN, side_fn, NULL),                   /* applied by the shell's next tick, like the next one */
    B(SID_SIDE_INVERT, side_invert, NULL),
    BV(SID_SCREEN_OFF, screen_off_s, apply_screen_off, V_SCROFF),
    B(SID_CPU, cpu_profile, apply_cpu),
    B(SID_WIFI_PS, wifi_ps, NULL),                   /* read at each screen-off edge (core/net_power.c) */
    B(SID_LOCK, lock_on_wake, NULL),
    B(SID_INCOGNITO, incognito, NULL),
    B(SID_TIME_AUTO, time_auto, set_time_auto_apply),
    BV(SID_CLOCK, time_24h, NULL, V_FLIP),
    B(SID_AUTO_UPDATE, auto_update, NULL),           /* read at most once a minute (settings_update_auto.c) */
};
#define NBINDS ((int)(sizeof(BINDS) / sizeof(BINDS[0])))

static const pref_bind_t *bind_of(set_id_t id) {
    for (int i = 0; i < NBINDS; ++i) if (BINDS[i].id == id) return &BINDS[i];
    return NULL;
}

int set_pref_has(set_id_t id) { return bind_of(id) != NULL; }

int set_pref_index(set_id_t id) {
    const pref_bind_t *b = bind_of(id);
    if (!b) return 0;
    int v = *(const int *)((const char *)prefs_get() + b->off);
    if (!b->vals) return v;
    for (int i = 0; i < b->nvals; ++i) if (b->vals[i] == v) return i;
    return id == SID_LIGHT_LOWBATT ? 1 : 0;   /* 2, the old "red steady" */
}

void set_pref_store(set_id_t id, int v) {
    const pref_bind_t *b = bind_of(id);
    if (!b || (b->vals && (v < 0 || v >= b->nvals))) return;
    if (b->vals) v = b->vals[v];
    sys_prefs_t p = *prefs_get();
    *(int *)((char *)&p + b->off) = v;
    sys_hw_prefs_save(&p);
    if (b->apply) b->apply(v);
}
