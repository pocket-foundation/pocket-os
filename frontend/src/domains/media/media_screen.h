/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include "core/screen.h"
const screen_vtable_t *media_screen_vtable(void);
/* The fullscreen music stage is showing an animated visualiser (main.c frame pacing). */
int media_screen_viz_visible(const app_ctx_t *ctx);
/* main.c idle-loop timeout (nothing animating, no recent input). cur: the screen
 * on top; music_playing: a song plays and the lock screen is off; game: a game
 * is running (on DOMAIN_GAMES that is its paused drawer). */
int media_screen_wait_ms(const app_ctx_t *ctx, domain_id_t cur, int music_playing, int game);
/* Leaving the video player (Home, another app) while a video plays pauses it
 * (user decision 2026-12-13); polled from media_session_sync() and the wait. */
void media_screen_leave_check(void);
/* Frame cap while a visualiser animates: 33 ms (30 fps), else 0 (main_wait.c). */
int media_viz_frame_ms(void);
/* recents_art provider for music and video rows (media_recent_art.c). */
#include "core/recents.h"
struct SDL_Texture *media_recent_art(struct SDL_Renderer *r, const recent_item_t *it);
