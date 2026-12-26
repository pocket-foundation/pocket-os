/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd hotkey manager (REQ §17.3-17.4): global chords from
 * hotkeys.conf, recognised here so they work whatever owns the screen.
 *
 * A global action fires as a virtual key on the pad (brightness down / up =
 * KEY_BRIGHTNESSDOWN / KEY_BRIGHTNESSUP, play / pause = KEY_MEDIA) and the
 * chord's button is consumed: the game or the UI never sees it (§17.4). The
 * factory quit binding (only inside ports) is passed through untouched. F1 /
 * F2 ship unbound (2026-12-09): they reach the pad as free keys unless a
 * binding takes them (hotkeys.conf without fkeys=free drops old f1 / f2
 * brightness, the former factory setting).
 *
 * Only when a global chord uses the modifier is the modifier itself held
 * back: a tap reaches the pad on release, a hold after HK_MOD_HOLD_MS, and any
 * other button flushes it first so modifier+X combos inside games keep their
 * order. Port quit (mod+start / hold) stays in port_watchdog.c.
 *
 * modifier + vol+/vol- = brightness (brightness_menu_vol=on, the default): the
 * modifier is then always held back and a hold alone never flushes it (so
 * MENU acts on release, one tap's length later than on press); the vol key is
 * consumed and sent as KEY_BRIGHTNESSUP / KEY_BRIGHTNESSDOWN, repeating while
 * held. In a port the UI is not running: main.c steps the backlight itself
 * (port_bright.c). */
#pragma once

#include "input_conf.h"

#define HK_MOD_HOLD_MS 400
/* modifier + vol: brightness repeats after HK_REPEAT_DELAY_MS, then every
 * HK_REPEAT_MS + 20 ms (one release / press pair per step). */
#define HK_REPEAT_DELAY_MS 400
#define HK_REPEAT_MS       130
/* Screenshot reaches the UI as KEY_SWITCHVIDEOMODE (227): the first code above
 * KEY_MEDIA (226), so it sorts last among SDL's raw buttons (index 21) and
 * indices 0..20 in frontend/src/main_input.c do not move. */
#define HK_KEY_SCREENSHOT 227

/* In-game shortcuts (Knulli / Batocera style), only while the UI's in-process
 * game runs (<run>/game-active) and only with the modifier held: the button is
 * consumed and its own virtual key is sent instead. Codes 228..236 sort right
 * after 227, so they are SDL raw buttons 22..30 and 0..21 never move
 * (frontend/src/main_input.c). Fn+L1 reuses HK_KEY_SCREENSHOT (21). Mapped by
 * function after buttons.conf (Fn + whatever acts as b pauses). */
#define HK_KEY_G_PAUSE  228   /* KEY_KBDILLUMTOGGLE  Fn+B     pause menu */
#define HK_KEY_G_RESET  229   /* KEY_KBDILLUMDOWN    Fn+A     reset */
#define HK_KEY_G_SAVE   230   /* KEY_KBDILLUMUP      Fn+Y     save state */
#define HK_KEY_G_LOAD   231   /* KEY_SEND            Fn+X     load state */
#define HK_KEY_G_SLOTUP 232   /* KEY_REPLY           Fn+Up    next slot */
#define HK_KEY_G_SLOTDN 233   /* KEY_FORWARDMAIL     Fn+Down  previous slot */
#define HK_KEY_G_REWIND 234   /* KEY_SAVE            Fn+Left  rewind (held) */
#define HK_KEY_G_FFWD   235   /* KEY_DOCUMENTS       Fn+Right fast forward toggle */
#define HK_KEY_G_QUIT   236   /* KEY_BATTERY         Fn+Start quit game */
#define HK_GAME_KEY_FIRST HK_KEY_G_PAUSE
#define HK_GAME_KEY_LAST  HK_KEY_G_QUIT
/* Music shortcuts, on every screen of the UI and in its games (not in a port,
 * where the UI is not running: hk_set_port): SDL raw 31..33. For them the
 * modifier is held back whenever the UI runs, so its tap acts on release
 * (and, without the brightness chord, a hold after HK_MOD_HOLD_MS). Not
 * 237..239 (KEY_BLUETOOTH, KEY_WLAN, KEY_UWB): the kernel's rfkill input
 * handler acts on those from any device. */
#define HK_KEY_G_MPLAY  241   /* KEY_VIDEO_NEXT        Fn+R1  music play / pause */
#define HK_KEY_G_MPREV  242   /* KEY_VIDEO_PREV        Fn+L2  previous song */
#define HK_KEY_G_MNEXT  243   /* KEY_BRIGHTNESS_CYCLE  Fn+R2  next song */
#define HK_MUSIC_KEY_FIRST HK_KEY_G_MPLAY
#define HK_MUSIC_KEY_LAST  HK_KEY_G_MNEXT

typedef void (*hk_emit_pin_fn)(int pin, int value);            /* the pin's own (remapped) key */
typedef void (*hk_emit_key_fn)(unsigned short code, int value); /* a virtual action key */

void hk_init(hk_emit_pin_fn pin_fn, hk_emit_key_fn key_fn);
void hk_configure(const input_conf_t *c);   /* call with no button held (start, SIGHUP) */
/* A physical change. Returns 1 = pass it to the pad, 0 = consumed. */
int  hk_button(int pin, int pressed, long now_ms);
/* ms until hk_tick() must run, or -1. */
long hk_deadline(long now_ms);
void hk_tick(long now_ms);
/* <run>/game-active (the UI's game is playing): enables the in-game shortcuts. */
void hk_set_game(int on);
/* <run>/port-active (a port owns the screen and the pad): no music shortcuts. */
void hk_set_port(int on);
