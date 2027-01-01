/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* Network settings internals (docs/ux/network-settings.md).
 *   settings_net.c        pocket-net jobs on worker threads, parsed state, polling
 *   settings_net_fake.c   dev-only canned backend (snapshot mode + POCKET_NET_FAKE)
 *   settings_wifi.c       wi-fi panel: rows, states, input
 *   settings_wifi_draw.c  wi-fi panel rendering
 *   settings_wifi_sheet.c network detail sheet + forget dialog (shared confirm dialog)
 *   settings_osk.c        password / network-name keyboard
 *   settings_bt.c         bluetooth panel
 * All parsed state is owned by the UI thread; workers only hand back raw output. */

#include "core/osk.h"
#include <SDL.h>
#include "core/screen.h"

#define NET_NAME   64
#define NET_SCAN_MAX  24
#define NET_SAVED_MAX 32
#define NET_BT_MAX    16

/* WS_RECONNECTING: an unasked drop < 2 min ago, rejoin running (pocket-net wifi-relink). */
typedef enum { WS_OFF = 0, WS_IDLE, WS_CONNECTING, WS_CONNECTED, WS_FAILED, WS_RECONNECTING } wifi_state_t;

typedef struct {
    int known;          /* a wifi-status answer has arrived */
    int hw;             /* adapter present */
    int enabled;
    wifi_state_t state;
    int dbm;            /* 0 = no reading */
    int saved, autojoin;
    char ssid[NET_NAME];
    char ip[48];
    char reason[24];    /* wrong_password / unreachable / no_address */
    int since;          /* seconds connected, -1 = unknown */
    char inet[16];      /* ok / no_dns / no_internet / no_gateway / "" = not checked yet */
    long drop_at;       /* last unasked drop this boot (unix time), 0 = none */
    char drop[64];      /* its cause in words */
} wifi_status_t;

/* Connected, yet the router or the internet does not answer (wifi-inet-check). */
int net_no_internet(const wifi_status_t *w);

typedef struct { char ssid[NET_NAME]; int dbm; char sec[8]; } wifi_scan_t;   /* sec: PSK OPEN EAP SAE WEP */
typedef struct { char ssid[NET_NAME]; int autojoin, hidden, open; } wifi_saved_t;
typedef struct { char mac[24]; char name[NET_NAME]; char icon[24]; int connected; } bt_dev_t;   /* icon: BlueZ class, may be empty */

typedef struct {
    int known, enabled, connected;
    char device[NET_NAME];
} bt_status_t;

/* Job tags: one worker per tag at a time. */
typedef enum {
    J_STATUS = 0, J_SCAN, J_SAVED, J_CONNECT, J_CANCEL, J_FORGET, J_AUTOJOIN, J_WIFI_TOGGLE,
    J_BT_STATUS, J_BT_PAIRED, J_BT_SCAN, J_BT_PAIR, J_BT_CONNECT, J_BT_DISCONNECT, J_BT_FORGET,
    J_BT_TOGGLE, J_COUNT
} net_job_t;

/* Which overlay the network settings show (one at a time, stacked visually). */
typedef enum {
    NP_CLOSED = 0, NP_WIFI, NP_OSK, NP_SHEET, NP_FORGET, NP_BT, NP_BT_SHEET, NP_BT_FORGET
} net_panel_t;
extern net_panel_t g_net_panel;

/* ---- settings_net.c ---- */
int  net_backend(void);                 /* pocket-net present, or the dev fake */
int  net_busy(net_job_t j);
/* Starts `pocket-net argv...` on a worker; stdin_data (nullable) is written to its
 * stdin and wiped. arg is a caller tag echoed back (e.g. the network name). */
int  net_spawn(net_job_t j, const char *const *argv, const char *stdin_data, const char *arg);
const wifi_status_t *net_wifi(void);
int  net_scan_list(const wifi_scan_t **out);    /* count; strongest first */
int  net_saved_list(const wifi_saved_t **out);  /* most recently used first */
int  net_scan_seen(void);                       /* at least one scan finished since the panel opened */
void net_scan_reset(void);
const bt_status_t *net_bt(void);
int  net_bt_paired(const bt_dev_t **out);
int  net_bt_nearby(const bt_dev_t **out);
const char *net_result_text(const char *out);   /* value of "result=" in an output */
void net_mark_settings_visible(void);
void net_pop_jobs(app_ctx_t *ctx);   /* UI thread: dispatch finished jobs */
Uint32 net_settings_seen(void);
void net_quiet(void);        /* user changed wi-fi: no "disconnected" toast for a while */
int  net_quiet_now(void);

/* ---- settings_net_fake.c ---- */
int  net_fake_on(void);
/* Canned run of argv; returns malloc'd output, sets *rc and *delay_ms. */
char *net_fake_exec(const char *const *argv, const char *stdin_data, int *rc, Uint32 *delay_ms);

/* ---- settings_wifi.c ---- */
void wifi_panel_open(void);
void wifi_panel_action(app_ctx_t *ctx, input_action_t act);
const char *wifi_panel_hint(void);
void wifi_on_result(app_ctx_t *ctx, net_job_t j, int rc, const char *out, const char *arg);
void wifi_panel_tick(void);
/* Row model shared with settings_wifi_draw.c and the sheet. */
typedef enum { WR_SWITCH = 0, WR_NET, WR_ADD } wifi_row_kind_t;
typedef enum { WN_CURRENT = 0, WN_SAVED_IN, WN_OTHER, WN_SAVED_OUT } wifi_net_kind_t;
typedef struct {
    wifi_row_kind_t kind;
    wifi_net_kind_t nk;
    char name[NET_NAME];
    int dbm, level, secured, unsupported, saved, autojoin;
    wifi_state_t st;       /* WS_CONNECTED / WS_CONNECTING / WS_FAILED for the current row */
    const char *fail;      /* failure reason shown on this row, or NULL */
} wifi_row_t;
int  wifi_rows(const wifi_row_t **out, int *sel);
int  wifi_find(const char *name, wifi_row_t *out);
int  wifi_toggle_pending(void);
int  net_radio_to(int is_wifi);   /* on or off; while it is switched: what it will be */
void wifi_draw(app_ctx_t *ctx, SDL_Renderer *r);

/* ---- settings_wifi_sheet.c ---- */
void wifi_sheet_open(const char *name);
void wifi_sheet_action(app_ctx_t *ctx, input_action_t act);
void wifi_sheet_draw(app_ctx_t *ctx, SDL_Renderer *r);
const char *wifi_sheet_hint(void);
/* Confirm dialog {262, 264, 500, 240}: cancel (sel 0) / forget (sel 1). */
void net_confirm_draw(app_ctx_t *ctx, SDL_Renderer *r, const char *title, const char *l1,
                      const char *l2, int sel);

/* Sheet row at (x, y, w): label, optional sub-line, toggle (-1 = none), danger
 * label. Modern: 68 px, focus fill; console: PNL_ROW_H surface row, inverse focus. */
void net_sheet_row(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, int w, const char *label,
                   const char *sub, int toggle, int danger, int focused);

/* ---- settings_osk.c (keyboard itself: core/osk.h) ---- */
/* name_step: network-name entry (unmasked, no show key, 1..32, "next").
 * allow_empty: password step may be left empty (hidden open network). */
void osk_open(int name_step, const char *for_name, const char *initial, int allow_empty,
              const char *msg, int msg_err);

/* ---- settings_bt.c ---- */
void bt_panel_open(void);
void bt_panel_action(app_ctx_t *ctx, input_action_t act);
void bt_panel_draw(app_ctx_t *ctx, SDL_Renderer *r);
const char *bt_panel_hint(void);
void bt_on_result(app_ctx_t *ctx, net_job_t j, int rc, const char *out, const char *arg);
