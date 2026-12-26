/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Is there really a picture on the screen? Asked only while a new system is on trial
 * (main_screen.c, docs/ota-architecture.md §4.1). */
#include <stdint.h>

/* Each main loop pass until ready. 1 = fine, not on trial or not to be known; 0 = not yet.
 * A screen that is dark for certain restarts the handheld: after three such starts the old
 * system is back. */
int main_screen_ok(int screen_off);

/* A page of 32-bit pixels: 1 = a picture, 0 = one single colour or see-through (shows black). */
int main_screen_picture(const uint32_t *px, long n);
