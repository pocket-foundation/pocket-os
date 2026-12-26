/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* Settings -> connections -> remote login over usb: controller-first panel, global
 * top-bar indicator and state toasts. Backend: /usr/libexec/pocketos/pocket-usbdebug
 * (daemon pocket-usbnet, configfs CDC ECM + DHCP + Dropbear on 192.168.7.2). */

#include <SDL.h>
#include "core/screen.h"
#include "core/theme.h"

enum {
    USB_ST_DISABLED = 0,
    USB_ST_WAITING,
    USB_ST_CONNECTED,
    USB_ST_READY,
    USB_ST_ERROR
};

typedef struct {
    int loaded;
    int enabled;
    int state;
    char state_raw[16];
    char interface[16];
    char ip[32];
    char host_ip[32];
    char udc[64];
    char udc_state[32];
    char ssh_listening[64];
    char error_class[32];
    char error[192];
    char hint[224];
    char last_event[192];
    char kernel_support[96];
    int cable_online, host_detected, usb_link, iface_up, ip_ok, dhcp_ok, ssh_ready, ssh_owned;
    long connected_since;
} usb_debug_status_t;

typedef struct { char name[32], result[8], detail[160]; } usb_diag_check_t;
typedef struct { char key[32], val[180]; } usb_diag_info_t;

void        settings_usb_tick(app_ctx_t *ctx);   /* shell, every rendered frame */
void        settings_usb_sync(void);             /* settings entry: refresh row summary */
void        settings_usb_open(app_ctx_t *ctx);
int         settings_usb_is_open(void);
void        settings_usb_on_action(app_ctx_t *ctx, input_action_t act);
void        settings_usb_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *settings_usb_hint(void);
int         settings_usb_animating(void);        /* a helper job is running */
const char *settings_usb_summary(void);
int         settings_usb_state_code(void);       /* small fingerprint input for idle redraws */
int         settings_usb_topbar(const app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th,
                                int rx, int mid);  /* returns width used (0 = hidden) */

const usb_debug_status_t *settings_usb_status(void);
int         settings_usb_busy(void);
int         settings_usb_toggle_pending(void);   /* 1 turning on, -1 turning off, 0 none */
int         settings_usb_view(void);             /* 0 main, 1 diagnostics */
int         settings_usb_sel(void);              /* focused main row: 0 toggle, 1 diagnostics */
int         settings_usb_diag_details(void);     /* diagnostics sub-page: checks or details */
int         settings_usb_diag_loading(void);
const usb_diag_check_t *settings_usb_checks(int *n);
const usb_diag_info_t  *settings_usb_infos(int *n);
const char *settings_usb_state_label(int st);
void        settings_usb_usb_glyph(SDL_Renderer *r, int cx, int cy, int size, SDL_Color c);
