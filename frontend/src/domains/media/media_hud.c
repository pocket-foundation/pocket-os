/* SPDX-License-Identifier: AGPL-3.0-only */
/* The idle "nothing loaded" state, Keybed style (the queue panel lives in
 * media_queue.c, the fullscreen HUD in media_fs.c). */
#include "domains/media/media_ui.h"
#include "domains/media/media_session.h"
#include "core/sprite.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

void media_idle_render(app_ctx_t *ctx, SDL_Renderer *r, int is_music) {
    int down = is_music && !media_session_connected() && !media_session_status()->title[0];   /* not "nothing playing" */
    media_empty(r, app_font(ctx), app_theme(ctx), 172, is_music ? APPICON_MUSIC : APPICON_VIDEO, NULL,
                down ? "The music service isn't running" : is_music ? "Nothing playing" : "No video loaded",
                down ? "Music can't play until it starts. Restart the handheld to start it again."
                     : is_music ? "Choose a track from your library to start listening."
                                : "Pick something to watch from your video library.",
                "Open library", ICON_LIST, is_music ? "SD1 / music" : "SD1 / videos");
}
