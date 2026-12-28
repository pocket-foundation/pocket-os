/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The fourth list of Play Time: everything unlocked, of all games together, the newest on top. Read from
 * what the card keeps of each game (achv_data.h) when the list opens; nothing is asked of the site. */
#include "core/screen.h"

int  games_dash_achv_load(void);              /* how many; the cursor's row stays findable by games_dash_achv_at() */
void games_dash_achv_free(void);
unsigned games_dash_achv_id(int i);           /* of row i, 0 = no such row */
int  games_dash_achv_at(unsigned id);         /* its row now, -1 = gone */
void games_dash_achv_row(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, SDL_Rect box, int pic, int in, int i, int foc);
void games_dash_achv_empty(const char **head, const char **text);   /* why there is none */

void games_dash_achv_open(int i);             /* the list of that game, on this one */
int  games_dash_achv_shown(void);             /* that list is open: it takes the buttons and the screen (achv_list.h) */
