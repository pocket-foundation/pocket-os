/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include "core/screen.h"
const screen_vtable_t *photos_screen_vtable(void);
/* A slideshow is on screen: main_idle.c blocks the screen timeout (like video). */
int  photos_slideshow_running(void);
/* Joins the decoder thread and frees textures: call before SDL_DestroyRenderer. */
void photos_shutdown(void);
