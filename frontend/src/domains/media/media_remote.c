/* SPDX-License-Identifier: AGPL-3.0-only */
/* Music that comes out of a browser (docs/web-companion.md "One player"): the
 * words that say so, bringing the sound back, and the messages when that browser
 * went away or can't play. pocket-musicd owns where the sound goes; this side
 * reads it from the normal status sync, so there is no extra polling. The media
 * keys need nothing special: the daemon tells the browser what they did. R3
 * brings the sound back, on the media card and on the player. */
#include "domains/media/media_session.h"
#include "domains/media/media_session_priv.h"

#include <stdio.h>
#include <string.h>

int media_remote_on(void) { return media_session_connected() && media_session_status()->out && !media_session_cur_video(); }

const char *media_remote_words(char *buf, int cap) {
    const music_status_t *s = media_session_status();
    const char *n = s->out_name[0] ? s->out_name : "a browser";
    if (s->out_err == 1) snprintf(buf, (size_t)cap, "Tap play on %s", n);
    else if (s->out_err == 2) snprintf(buf, (size_t)cap, "Can't play on %s", n);
    else snprintf(buf, (size_t)cap, "%s on %s", s->playing ? "Playing" : "Paused", n);
    return buf;
}

void media_remote_sync(const music_status_t *st) {
    static int init, lost, err;
    static char name[sizeof(st->out_name)], msg[160];
    if (st->shuffle >= 0) media_prefs_rw()->shuffle = st->shuffle;   /* one setting, wherever it was changed */
    if (st->repeat >= 0 && st->repeat < REPEAT_COUNT) media_prefs_rw()->repeat = (media_repeat_t)st->repeat;
    const char *n = name[0] ? name : "the browser";
    if (init && st->out_lost != lost) {
        snprintf(msg, sizeof(msg), "%s went away, music paused", n);
        media_mq_toast(msg);
    }
    if (st->out && st->out_name[0]) snprintf(name, sizeof(name), "%s", st->out_name);
    if (init && st->out && st->out_err != err && st->out_err) {
        if (st->out_err == 1) snprintf(msg, sizeof(msg), "Tap play on %s to hear it", n);
        else snprintf(msg, sizeof(msg), "%s can't play this song", n);
        media_mq_toast(msg);
    }
    lost = st->out_lost;
    err = st->out ? st->out_err : 0;
    init = 1;
}

int media_remote_home(app_ctx_t *ctx) {
    if (!media_remote_on()) return 0;
    char resp[64] = "";
    int rc = music_client_cmd("OUTPUT handheld", resp, sizeof(resp));
    if (rc == 0 && strncmp(resp, "ERR released", 12) == 0 && media_mq_reacquire()) rc = music_client_cmd("OUTPUT handheld", resp, sizeof(resp));
    media_session_sync();
    if (rc == 0 && strncmp(resp, "OK", 2) == 0) shell_toast(ctx, "The sound is back here", 0);
    else shell_toast(ctx, rc == 0 && strncmp(resp, "ERR released", 12) == 0 ? "Close the game first" : "Couldn't bring the sound back", 1);
    return 1;
}

void media_remote_volume(int delta) {
    int v = media_session_status()->out_vol + delta;
    char cmd[24];
    snprintf(cmd, sizeof(cmd), "OVOL %d", v < 0 ? 0 : v > 100 ? 100 : v);
    media_session_cmd(cmd);
}

void media_stop_here(void) { if (!media_remote_on()) media_stop_active(); }
