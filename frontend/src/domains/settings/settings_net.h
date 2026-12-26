/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* Settings -> connections (docs/ux/network-settings.md). Public seam for the
 * settings screen, the shell top bar and the Control Center. Every pocket-net
 * call runs on a worker thread; nothing here blocks the UI. */

#include <SDL.h>
#include "core/screen.h"

/* Shell, once per frame: finished jobs, polling, global network toasts. */
void        settings_net_tick(app_ctx_t *ctx);
void        settings_net_close(void);   /* HOME left settings with a panel open: no polls or scans behind */
void        settings_net_refresh_async(void);  /* status refresh (screen entry, Control Center open) */
int         settings_net_radio_pending(int is_wifi);
void        settings_net_open_wifi(app_ctx_t *ctx);
void        settings_net_open_bt(app_ctx_t *ctx);
int         settings_net_is_open(void);
int         settings_net_animating(void);   /* panel open or a pocket-net job running: keep frames coming */
void        settings_net_on_action(app_ctx_t *ctx, input_action_t act);
void        settings_net_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *settings_net_hint(void);
/* Settings rows: "unavailable" / "off" / "not connected" / "connecting…" / name. */
const char *settings_net_wifi_summary(void);
const char *settings_net_bt_summary(void);
/* Quick toggles for the Control Center (no-op + 0 when pocket-net is missing). */
int         settings_net_available(void);
int         settings_net_radio_on(int is_wifi);
int         settings_net_radio_toggle(int is_wifi);  /* 1 = started */
/* Control Center tile sub-lines and status strip text (§8.2). */
const char *settings_net_wifi_tile(void);
const char *settings_net_bt_tile(void);
const char *settings_net_wifi_strip(void);
/* Top-bar glyph (§8.1), a kb_wifi() level: -1 = draw nothing (no adapter),
 * KB_WIFI_OFF = slashed, 0 = unlit (not connected), 1..4 = signal, or the
 * joining sweep while settings_net_animating(). */
int         settings_net_bar_level(void);
/* Device address when connected, else "". */
const char *settings_net_address(void);
/* This handheld's own login password, "" until remote login was on once (pocket-login-pass). */
const char *settings_net_ssh_pass(void);
/* Choosing another one (settings_ssh.c): the shared keyboard over the rows. */
void        settings_ssh_pass_open(void);
void        settings_ssh_pass_close(void);
int         settings_ssh_pass_is_open(void);
void        settings_ssh_pass_on_action(app_ctx_t *ctx, input_action_t act);
void        settings_ssh_pass_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *settings_ssh_pass_hint(void);
/* SSH (dropbear) switch, settings_ssh.c. set returns the resulting state. */
int         settings_net_ssh_enabled(void);
int         settings_net_ssh_set(app_ctx_t *ctx, int on);
