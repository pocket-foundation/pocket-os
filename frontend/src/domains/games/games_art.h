/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* Games wall <-> game art glue (docs/ux/scraper.md §2.1, §6.2): option rows, the
 * fix sheet over the wall, cover pop-in, the play hold. */
#include "core/screen.h"
#include "domains/games/games_opts.h"
#include "domains/games/games_wall.h"

/* Every loop: play hold, cover cache flush on new art (<= every 2 s).
 * Returns 1 once when a run finished / stopped (library rescan for new names). */
int  games_art_bg(int game_running);
void games_art_option(app_ctx_t *ctx, gopt_t o, int con, const wall_ref_t *focused);
/* Fix sheet over the wall. */
int  games_art_overlay_open(void);
void games_art_overlay_action(app_ctx_t *ctx, input_action_t act);
void games_art_overlay_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *games_art_overlay_hint(void);
/* What the Covers entry of the rail says: how many games have one, or how far the job is. */
void        games_art_pane_words(char *out, size_t cap);
/* "Covers 412 / 2,312" while a job runs, else NULL. */
const char *games_art_meta(void);
/* Register the game art hub screen (main.c registers the games screens through
 * game_overlay_register). */
void games_art_shutdown(void);
