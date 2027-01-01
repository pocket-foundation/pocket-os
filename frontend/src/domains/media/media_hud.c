/* SPDX-License-Identifier: AGPL-3.0-only */
/* The idle "nothing loaded" state, Keybed style (the queue panel lives in
 * media_queue.c, the fullscreen HUD in media_fs.c). */
#include "domains/media/media_ui.h"
#include "domains/media/media_dots.h"
#include "domains/media/media_session.h"
#include "core/sprite.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

void media_idle_render(app_ctx_t *ctx, SDL_Renderer *r, int is_music, const char *back) {
    int down = is_music && !media_session_connected() && !media_session_status()->title[0];   /* not "nothing playing" */
    if (ui_dots()) { md_idle_render(ctx, r, is_music, down, back); return; }
    if (ui_console() && !down) {   /* the controller says the rest: A opens the library */
        const ui_metrics_t *m = ui_m();
        media_appicon(r, app_theme(ctx), is_music ? APPICON_MUSIC : APPICON_VIDEO, 140, (SCREEN_W - 140) / 2, 170);
        font_draw_center(app_font(ctx), r, "Nothing is playing", SCREEN_W / 2, kb_ty(356, m->primary_px), m->primary_px, FONT_BOLD, (SDL_Color){243, 244, 248, 255});
        media_pad_render(ctx, r, is_music, 1, back);
        return;
    }
    media_empty(r, app_font(ctx), app_theme(ctx), 172, is_music ? APPICON_MUSIC : APPICON_VIDEO, NULL,
                down ? "The music service isn't running" : is_music ? "Nothing playing" : "No video loaded",
                down ? "Music can't play until it starts. Restart the handheld to start it again."
                     : is_music ? "Choose a track from your library to start listening."
                                : "Pick something to watch from your video library.",
                "Open library", ICON_LIST, is_music ? "SD1 / music" : "SD1 / videos");
}
