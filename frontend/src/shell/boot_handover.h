/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* Boot animation hand-over, exit part 2 (docs/ux/boot-animation.md §5).
 *
 * pocket-boot (daemons/pocket-boot) animates the splash until the UI is ready.
 * On the UI's first frame Home is rendered once into a texture (top-bar logo
 * and wordmark left out) and pocket-boot gets SIGUSR1; while it plays its exit
 * part 1 the UI must not touch the framebuffer (BOOT_HO_HOLD). Once it is gone
 * the mark flies from the splash spot into the top-bar slot while Home fades
 * in over the Onyx canvas (520 ms), then normal rendering takes over. */

#include <SDL.h>
#include "shell/shell.h"

enum {
    BOOT_HO_NONE = 0,  /* not (or no longer) handing over: render normally */
    BOOT_HO_DRAWN,     /* the hand-over drew this frame: present + blit it */
    BOOT_HO_HOLD,      /* pocket-boot still owns the screen: do not blit */
};

/* Arms the hand-over if pocket-boot is running (its pid file is
 * /run/pocket-boot.pid, or $POCKETOS_BOOT_PIDFILE for desktop tests). */
int boot_handover_begin(void);
int boot_handover_active(void);
int boot_handover_frame(app_ctx_t *ctx, SDL_Renderer *r);
