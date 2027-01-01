/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* What osk.c shows its drawing in the new look (osk_dots.c). */
#include "core/osk.h"

typedef struct {
    const char *title, *place, *submit, *msg;
    int msg_err, password, shift, sym, reveal, r, c;   /* r 0..3; c 0..9 letters, 10 and 11 the keys at the right */
} osk_view_t;
void osk_view(osk_view_t *v);
char osk_char(int row, int col);
void osk_shown(font_ctx_t *f, char *out, size_t cap, int avail, int px);   /* masked or plain, the end stays in sight */
int  osk_side_n(int row);                                                 /* keys at the right of a row: 1 or 2 */
const char *osk_side(int row, int k, const char **button);                /* its name, and the button that does the same */
void osk_dots_draw(app_ctx_t *ctx, SDL_Renderer *r);
