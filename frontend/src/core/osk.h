/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* On-screen keyboard panel (docs/ux/network-settings.md §7, docs/ux/scraper.md
 * §9.1): 10-key grid with number row, shift, symbols, space, delete and a submit
 * key. Panel {112, 96, 800, 556}. One keyboard at a time; the typed text lives
 * only in this buffer and is wiped on reset. Callers: Wi-Fi password / network
 * name (settings), game art search and "name shown" (games). */

#include <SDL.h>
#include "core/screen.h"

typedef enum { OSK_NONE = 0, OSK_CANCEL, OSK_SUBMIT } osk_event_t;

typedef struct {
    const char *title;        /* "password for home", "search super nintendo art" */
    const char *placeholder;  /* muted text while empty */
    const char *submit;       /* submit key + START hint label: "join", "next", "search", "save" */
    int password;             /* masked text with a show / hide key */
    int maxlen;               /* <= 80 */
    int minlen;               /* shorter text is refused with short_msg (0 = 1) */
    int allow_empty;          /* empty text may be submitted */
    const char *short_msg;    /* shown when the text is too short */
} osk_cfg_t;

void        osk_open_cfg(const osk_cfg_t *cfg, const char *initial, const char *msg, int msg_err);
osk_event_t osk_action(input_action_t act);
const char *osk_text(void);
/* Replace the line under the field (live feedback, e.g. search match counts) without
 * moving the key focus. msg NULL clears it. */
void        osk_set_msg(const char *msg, int msg_err);
void        osk_wipe(void);
void        osk_reset(void);   /* wipe + hide the password again (panel closed) */
void        osk_draw(app_ctx_t *ctx, SDL_Renderer *r);
const char *osk_hint(void);
/* New look: osk_draw() fills the page above the hint bar, so the shell leaves its top band out while it does.
 * osk_draw_keys(): only the keys (y 448 to 704), for a page that shows the text itself (Search). */
void        osk_draw_keys(app_ctx_t *ctx, SDL_Renderer *r);
void        osk_frame_begin(void);   /* the shell, before a frame */
int         osk_is_page(void);
