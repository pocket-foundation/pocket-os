/* SPDX-License-Identifier: AGPL-3.0-only */
/* Music keys that work on every screen: play / pause, previous and next for
 * the item that is current in the one player queue (a song, or a video of a
 * mixed queue). Reached by the hotkey chords (pocket-inputd: modifier + R1 /
 * L2 / R2 -> ACT_GK_MPLAY / MPREV / MNEXT, and the play / pause hotkey or a
 * headset button -> ACT_PLAY_PAUSE) from shell_dispatch before any screen,
 * the lock screen included. A chord says what it did in a toast that names the
 * item; nothing else on most screens does. The work is media_transport()
 * (domains/media/media_card.c), shared with the media card's keys. */
#include "shell/shell_priv.h"
#include "domains/media/media_session.h"

int shell_music_key(app_ctx_t *ctx, input_action_t act) {
    if (act == ACT_PLAY_PAUSE) { media_session_toggle_active(); return 1; }   /* headset button, screen off: no toast */
    if (act < ACT_GK_MPLAY || act > ACT_GK_MNEXT) return 0;
    media_transport(ctx, act == ACT_GK_MPLAY ? 0 : act == ACT_GK_MNEXT ? 1 : -1, 1);
    return 1;
}
