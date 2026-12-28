/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The card that slides in when an achievement is unlocked: top left, four seconds, one after another. */
#include "shell/shell.h"

void achv_card_push(const char *title, int points, const char *badge);   /* badge "" = no picture */
void achv_card_begin(int got, int all, int offline);   /* once when a game starts that has some; without the sound */
void achv_card_clear(void);
int  achv_card_mark(app_ctx_t *ctx, SDL_Renderer *r);   /* draws it; r NULL = only says what it would (0 = nothing) */
