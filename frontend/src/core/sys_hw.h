/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <stddef.h>

/* settings.conf (core/prefs.c). Extend here, never with positional initialisers:
 * every writer loads, changes its fields and saves, so unknown fields survive. */
typedef struct {
    int theme_idx;
    int brightness;   /* 10..100 */
    int master_vol;   /* 0..150 */
    int game_vol;     /* 0..100, game channel (100 = follow master) */
    int music_vol;    /* 0..100, music channel (100 = follow master) */
    int screen_off_s; /* 15, 30 (default), 60, 120, 300; 0 = never */
    int vol_boost;    /* 0 = none, 1 = +25 %, 2 = +50 % (mixer max 100/125/150) */
    int reader_serif; /* 1 = serif body text in the reader */
    int reader_size;  /* 0..3 = 26/30/34/38 px */
    int reader_paper; /* 1 = warm paper tint in the reader (ebook menu) */
    int video_resume; /* 0 = resume where you left off, 1 = always restart */
    int cpu_profile;  /* SYS_CPU_* */
    int bg_music;     /* 1 = music keeps playing when a game starts */
    int show_hidden;  /* 1 = show dot-entries and folders marked with a ".hidden" file */
    int sort_order;   /* 0 = name, 1 = recent (mtime), 2 = size */
    int ui_sounds;    /* 0 = off, 1 = subtle (default), 2 = crisp (core/sfx.h) */
    int time_auto;    /* 1 = NTP sets the clock when wi-fi connects (docs/date-time.md) */
    int time_24h;     /* 1 = 24-hour clock in the top bar */
    int time_zone;    /* index into core/clock_tz.c (0 = UTC) */
    int game_resume;  /* auto-save on quit; launch: 0 off, 1 quick resume (default), 2 ask first */
    int video_off;    /* video playing at display off: 0 = pause (default), 1 = keep audio */
    int lock_on_wake; /* 1 = the screen going off (timeout, display off, sleep) locks (on by default, user decision 2026-12-12) */
    int dnd;          /* 1 = do not disturb: unsolicited non-critical toasts are kept quiet */
    int led_template; /* settings > look > light colours: index into core/leds.c (0 = standard) */
    int led_bright;   /* 0 low (default), 1 medium, 2 high */
    int led_effect;   /* kept, ignored: lights are always steady for now (core/leds.c) */
    int led_screenoff;/* lights when screen off: 0 off (default), 1 dim, 2 keep */
    int led_lowbatt;  /* low battery lights: 0 no change, 1 red (default), 2 red (old "red steady"), 3 amber, 4 dim, 5 off */
    int incognito;    /* 1 = recent activity and search history are not recorded (core/recents.h) */
    int wifi_ps;      /* 1 = wi-fi radio power save while the screen is off (core/net_power.h; default on) */
    int home_short;   /* HOME press: 0 = Recents (default; in a game: Switch game), 1 = pause menu only, 2 = off, 3 = go home (in a game: pause, again: home) */
    int home_long;    /* HOME held 0.6 s: 0 = app switcher (default), 1 = control center, 2 = screenshot, 3 = off */
    int side_fn;      /* side switch on: core/side_switch.h SIDE_FN_* (0 = silent, default) */
    int side_invert;  /* 1 = the other switch position is "on" (default: raw level 1 = on) */
    int game_rewind;  /* 1 = rewind in NES, SNES, Mega Drive, GB, GBC and GBA games (modifier + left; default on, games_rewind.h) */
    int turbo_key;    /* turbo in games: 0 = F1, 1 = F2, 2 = off (domains/games/games_turbo.h) */
    int game_ff_speed;/* fast forward speed in games: 2, 3 (default) or 4 times (domains/games/games_ff.h) */
    int duo_seen;     /* how often the keys of a console with two screens were used, until their hints go (domains/games/retroarch_duo.h) */
    int duo_pen;      /* Nintendo DS, the right stick: 0 = its position is the pen's place, back in the middle when let go (default), 1 = it pushes the pen, which stays */
    int ui_mode;      /* interface: 0 = console ui (Roomy, default), 1 = modern ui (Keybed); core/ui.h */
    int ui_look;      /* 1 = Console UI, dots on black (default, ui_dots()), 0 = Classic UI (the Console UI of 1.0.4) */
    int ui_light;     /* the new Console UI only: 0 = dark (default), 1 = light (ui_light()) */
    int ui_text;      /* console ui text size: 0 standard, 1 large, 2 extra large */
    int ui_motion;    /* transitions: 0 on (default), 1 reduced, 2 off (core/motion.h) */
    int swap_ab;      /* 1 = the bottom button (B) confirms and A goes back, in PocketOS only: games never see it (core/ui.h ui_swap_ab) */
    int swap_moved;   /* 1 = the swap of 1.0.0, which also reached the games, was looked for (ctrl_conf.c ctrl_swap_move) */
    int port_buttons; /* PortMaster ports: 0 = PocketOS layout (A right, B bottom; default), 1 = Xbox layout (A bottom) */
    int lock_wall;    /* wallpaper: 0 = never chosen (hills), 1..68 stock, 100 = the user's picture, 101 = plain (core/wallpaper.h) */
    int wall_daily;   /* new wallpaper every day: 0 off (default), 1 from all, 2..7 from one collection */
    int wall_day;     /* the day of the last daily change, 20261224; 0 = none */
    int wall_recent[5];/* the last stock wallpapers used, newest first; 0 = none */
    int auto_update;  /* automatic updates: 0 off, 1 check only (default), 2 check + download on the charger (docs/system-maintenance.md) */
    char passcode[40];/* lock passcode as "<salt hex>:<hash hex>" (core/lock.c); "" = none, never the code itself */
} sys_prefs_t;

enum { SYS_CPU_BALANCED = 0, SYS_CPU_POWERSAVE = 1, SYS_CPU_TURBO = 2 };

int  sys_hw_is_handheld(void);
void sys_hw_set_volume(int pct);
void sys_hw_set_brightness(int pct);
int  sys_hw_get_brightness(void);
/* Screen timeout (docs/ux/screen-timeout.md). None of these change the saved
 * brightness. level: percent of the light the user chose (core/light.h). */
void sys_hw_backlight_level(int pct);
void sys_hw_backlight_off(void);
void sys_hw_backlight_on(void);    /* restores the user's brightness */
/* Screen off: fb0 layer off (1) / back on before the first lit frame (0). This
 * alone leaves the display engine scanning out at 60 Hz (vsync irq). The caller
 * keeps the backlight off across the unblank. */
void sys_hw_display_blank(int on);
/* LCD output (display engine + DSI + panel) off (0, on a worker: ~1 s) / back on
 * (1, synchronous: ~0.9 s panel init; a no-op when it is already on). on = 1 also
 * repairs an output left off by a crash. Handheld only. */
void sys_hw_display_engine(int on);
/* Screen off: battery sampled every 30 s instead of 5 s (1); a fresh sample at once (0). */
void sys_hw_battery_slow(int on);
/* On while a game plays: a worker thread takes the samples, not the caller. */
void sys_hw_battery_worker(int on);
int  sys_hw_speaker_out(void);   /* 1 = sound goes to the speaker: no headphones, no bluetooth sink */
/* Side switch "silent": speaker amp held off (headphones and bluetooth keep
 * playing). Also writes / removes /run/pocketos/speaker-mute, which
 * pocket-audio-route and pocket-inputd (port_levels.c) honour. Handheld only. */
void sys_hw_set_speaker_mute(int on);
int  sys_hw_speaker_muted(void);
/* cpufreq governor for every policy (handheld only). */
void sys_hw_set_cpu_profile(int profile);
/* Lowest clock the governor may use (a game plays): the first step at or above khz, within
 * the profile's cap; khz + 1 / khz - 1 of the current floor are the next steps up and down.
 * 0 = none. Returns the step now set, 0 without cpufreq. */
int  sys_hw_cpu_floor(int khz);
/* Nice value of the calling thread (0 = normal, below = ahead of the others); threads it starts
 * from now on get the same. Handheld only. */
void sys_hw_nice(int nice);
/* Hold CPU at its lowest frequency while the screen is off (cuts twi6 regulator traffic). */
void sys_hw_cpu_screen_off(int off);
/* Charger present (charging or full). */
int  sys_hw_charger_present(void);
/* pct -1 if unknown; charging = 1 only while actually charging (status "Charging"). */
void sys_hw_get_battery(int *pct, int *charging);

/* Low-battery policy (handheld only; poll every frame, samples every 5 s).
 * SYS_BATT_WARN: show msg as a toast (at 10 % and 5 %, once each).
 * SYS_BATT_CRITICAL: <= 2 % on 3 consecutive samples, no charger: shut down cleanly. */
enum { SYS_BATT_NONE = 0, SYS_BATT_WARN = 1, SYS_BATT_CRITICAL = 2 };
int  sys_hw_battery_event(char *msg, size_t cap);

/* 1 for ~1.5 s after a resume from sleep: ignore power-key events so the wake
 * press/release cannot immediately send the device back to sleep. */
int  sys_hw_power_key_blocked(void);
/* wlan0 link: -1 no adapter, 0 down, 1 up (cached 5 s). */
int  sys_hw_wifi_state(void);
/* Radio power save on/off through `pocket-net wifi-powersave` (detached; the
 * helper also records the wish in /run/pocketos/wifi-ps-desired so a rejoin
 * keeps it). Policy lives in core/net_power.c. Handheld only. */
void sys_hw_wifi_powersave(int on);

/* Returns 0 on handheld action, 1 if skipped on desktop preview */
int  sys_hw_sleep(void);
int  sys_hw_reboot(void);
int  sys_hw_poweroff(void);

void sys_hw_prefs_load(sys_prefs_t *out);
int  sys_hw_prefs_save(const sys_prefs_t *in);   /* 0 = on the card */
void prefs_let_go(int remove);                   /* the file was reset (1: delete it) or restored (0): nothing here saves over it before the restart */
int  sys_hw_prefs_save_levels(const sys_prefs_t *in);   /* volume or brightness keys: the file follows a moment later (core/later.h) */
