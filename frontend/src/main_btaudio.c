/* SPDX-License-Identifier: AGPL-3.0-only */
/* Bluetooth audio output, UI side (main_btaudio.h, docs/bluetooth-audio.md). */
#include "main_btaudio.h"
#include "main_idle.h"
#include "core/audio_out.h"
#include "core/sys_hw.h"
#include "core/sys_hw_priv.h"   /* sys_hw_reapply_audio */
#include "domains/games/game_overlay_screen.h"
#include "domains/media/media_session.h"
#include "domains/media/video_player.h"

#include <stdio.h>

static int g_pending;   /* route changed during a game: move pocket-musicd after it */

static void on_connect(app_ctx_t *shell) {
    if (video_player_active()) {
        audio_out_take();             /* the single bluetooth stream goes to the video */
        video_player_reload_audio();
    } else if (game_overlay_running()) {
        g_pending = 1;                /* the core's SDL stream stays put until the game ends */
    } else {
        audio_out_reopen_music(1);    /* keeps playing, now on the sink */
    }
    sys_hw_reapply_audio();           /* bluetooth volume from the master level, amp off */
    if (main_idle_off()) return;
    char msg[128];
    snprintf(msg, sizeof(msg), "Playing on %.96s", audio_out_name());
    shell_toast(shell, msg, 0);
}

static void on_disconnect(app_ctx_t *shell) {
    int was_playing = media_session_now_playing();
    /* Never carry on through the speaker: pause, like a headphone unplug. */
    if (media_prefs_get()->video_playing) media_video_toggle();
    media_session_cmd("HUSH");
    if (video_player_active()) video_player_reload_audio();
    if (audio_out_taken()) audio_out_give();   /* dmix mixes again: music gets its stream back */
    else audio_out_reopen_music(0);
    g_pending = 0;
    sys_hw_reapply_audio();                    /* amp back on for the speaker route */
    if (main_idle_off()) return;
    shell_toast(shell, was_playing ? "Bluetooth audio disconnected, paused"
                                   : "Bluetooth audio disconnected", 0);
}

void main_btaudio_poll(app_ctx_t *shell) {
    if (!sys_hw_is_handheld()) return;
    if (audio_out_poll()) {
        if (audio_out_bt()) on_connect(shell);
        else on_disconnect(shell);
        return;
    }
    if (g_pending && !game_overlay_running()) {
        g_pending = 0;
        if (audio_out_bt()) audio_out_reopen_music(0);
    }
}
