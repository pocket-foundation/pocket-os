/* SPDX-License-Identifier: AGPL-3.0-only */
/* Music lists on top of pocket-musicd: the 3-band EQ (DSP + persistence live in
 * the daemon), liked songs (stored by path there), "play this list from here"
 * (QUEUE) and edits of the list that plays (QMOVE / QRM). Playlists:
 * media_playlists.c. */
#include "domains/media/media_session.h"
#include "domains/media/media_session_priv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- equaliser ---- */

static int g_eq[MEDIA_EQ_BANDS];

static void eq_send(void) {
    char cmd[48];
    snprintf(cmd, sizeof(cmd), "EQ %d %d %d", g_eq[0], g_eq[1], g_eq[2]);
    music_client_cmd(cmd, NULL, 0);   /* no status round trip: the EQ changes nothing on screen */
}

/* ---- crossfade / ReplayGain (daemon-side DSP, music.conf) ---- */

static int g_xfade = 0, g_rgain = 1;

static void playback_cmd(const char *cmd) {
    char resp[64] = "";
    int x = 0, g = 0, p = 0;
    if (music_client_cmd(cmd, resp, sizeof(resp)) == 0 && sscanf(resp, "PLAYBACK %d %d %d", &x, &g, &p) == 3) {
        g_xfade = x; g_rgain = g;
    }
}

int media_xfade_sec(void) { return g_xfade; }
int media_rgain_mode(void) { return g_rgain; }

void media_xfade_cycle(void) {
    char cmd[24];
    int next = g_xfade >= 6 ? 0 : (g_xfade / 2 + 1) * 2;   /* off -> 2 -> 4 -> 6 -> off */
    snprintf(cmd, sizeof(cmd), "XFADE %d", next);
    g_xfade = next;   /* shown at once; the reply confirms */
    playback_cmd(cmd);
}

void media_rgain_cycle(void) {
    char cmd[24];
    snprintf(cmd, sizeof(cmd), "RGAIN %d", (g_rgain + 1) % 3);
    g_rgain = (g_rgain + 1) % 3;
    playback_cmd(cmd);
}

const char *media_xfade_label(void) {
    static char b[16];
    if (g_xfade <= 0) return "Off";
    snprintf(b, sizeof(b), "%d s", g_xfade);
    return b;
}

const char *media_rgain_label(void) {
    static const char *const n[3] = {"Off", "Track", "Album"};
    return n[(g_rgain >= 0 && g_rgain < 3) ? g_rgain : 1];
}

void media_eq_pull(void) {
    char resp[64] = "";
    int b = 0, m = 0, t = 0;
    if (music_client_cmd("EQ", resp, sizeof(resp)) == 0 && sscanf(resp, "EQ %d %d %d", &b, &m, &t) == 3) {
        g_eq[0] = b; g_eq[1] = m; g_eq[2] = t;
    }
    playback_cmd("PLAYBACK");   /* once per (re)connection, like the EQ */
}

int media_eq_band(int band) { return (band >= 0 && band < MEDIA_EQ_BANDS) ? g_eq[band] : 0; }

const char *media_eq_band_name(int band) {
    static const char *const n[MEDIA_EQ_BANDS] = {"Bass", "Mid", "Treble"};
    return (band >= 0 && band < MEDIA_EQ_BANDS) ? n[band] : "";
}

void media_eq_adjust(int band, int delta) {
    if (band < 0 || band >= MEDIA_EQ_BANDS) return;
    int v = g_eq[band] + delta;
    v = v < -MEDIA_EQ_MAX_DB ? -MEDIA_EQ_MAX_DB : (v > MEDIA_EQ_MAX_DB ? MEDIA_EQ_MAX_DB : v);
    if (v == g_eq[band]) return;   /* held at the end stop: no command */
    g_eq[band] = v;
    eq_send();
}

void media_eq_reset(void) {
    if (media_eq_is_flat()) return;
    memset(g_eq, 0, sizeof(g_eq));
    eq_send();
}

int media_eq_is_flat(void) { return g_eq[0] == 0 && g_eq[1] == 0 && g_eq[2] == 0; }

/* ---- likes ---- */

void media_like_set(int lib_idx, int on) {
    on = on ? 1 : 0;
    char cmd[32];
    snprintf(cmd, sizeof(cmd), "LIKE %d %d", lib_idx, on);
    if (music_client_cmd(cmd, NULL, 0) == 0) { media_session_sync(); return; }   /* gen bump refetches */
    if (!media_demo()) return;
    int n = 0, qn = 0;
    music_track_t *lib = media_lib_rw(&n), *q = media_queue_rw(&qn);
    const music_status_t *st = media_session_status();
    if (lib_idx < 0) {
        if (qn > 0 && st->index >= 0 && st->index < qn) q[st->index].liked = on;
        else if (st->index >= 0 && st->index < n) lib[st->index].liked = on;
    } else if (lib_idx < n) {
        lib[lib_idx].liked = on;
    }
}

/* ---- play a list ---- */

static int *g_list;   /* library indices of the last QUEUE sent (q=2), for the playing marker */
static int  g_list_n;

int media_list_lib_index(int qpos, int qlen) {
    int li = (g_list && qlen == g_list_n && qpos >= 0 && qpos < g_list_n) ? g_list[qpos] : -1;
    return li >= 0 ? li : -1;   /* a playlist's video item has no library index */
}

void media_session_play_list(const int *lib_idx, int n, int start) { media_session_play_list_pl(lib_idx, n, start, -1); }

void media_session_play_list_pl(const int *lib_idx, int n, int start, int pl) {
    if (!lib_idx || n <= 0 || start < 0 || start >= n) return;
    int lib_n = 0;
    media_session_tracks(&lib_n);
    int whole = (n == lib_n);
    for (int i = 0; whole && i < n; ++i) whole = (lib_idx[i] == i);
    char small[32];
    /* The song already loaded, picked again from the same list: keep it going, the
     * caller just shows the player (user request: no restart from the start). */
    const music_status_t *st = media_session_status();
    if (st->title[0] && !st->kind) {
        if (whole && st->queue == 0 && st->index == lib_idx[start]) return;
        if (!whole && st->queue == 2 && st->index == start && g_list && g_list_n == n &&
            memcmp(g_list, lib_idx, (size_t)n * sizeof(int)) == 0) return;
    }
    if (whole) {   /* the library in its own order: the library queue (no copy in the daemon) */
        snprintf(small, sizeof(small), "LIBSELECT %d", lib_idx[start]);
        media_session_cmd(small);
        return;
    }
    size_t cap = (size_t)n * 14 + 32, off;
    char *cmd = malloc(cap);
    int *keep = malloc((size_t)n * sizeof(int));
    if (!cmd || !keep) { free(cmd); free(keep); return; }
    memcpy(keep, lib_idx, (size_t)n * sizeof(int));
    free(g_list);
    g_list = keep;
    g_list_n = n;
    off = (size_t)snprintf(cmd, cap, "QUEUE %d ", start);
    for (int i = 0; i < n && off + 16 < cap; ++i) {
        const char *sep = i ? "," : "";
        if (lib_idx[i] >= 0) off += (size_t)snprintf(cmd + off, cap - off, "%s%d", sep, lib_idx[i]);
        else if (lib_idx[i] <= -2 && pl >= 0) off += (size_t)snprintf(cmd + off, cap - off, "%sv%d:%d", sep, pl, -2 - lib_idx[i]);
    }
    media_session_cmd(cmd);
    free(cmd);
}

/* ---- edit the list that plays (Up Next: move, remove) ---- */

/* The daemon turns the library queue into a list queue on the first edit:
 * the playing marker's position -> library map starts as the identity. */
static int list_from_library(void) {
    if (media_session_status()->queue != 0) return 0;
    int n = 0;
    media_session_tracks(&n);
    int *id = n > 0 ? malloc((size_t)n * sizeof(int)) : NULL;
    if (!id) return -1;
    for (int i = 0; i < n; ++i) id[i] = i;
    free(g_list);
    g_list = id;
    g_list_n = n;
    return 0;
}

int media_queue_move(int from, int to) {
    char cmd[40], resp[32] = "";
    if (from == to) return 0;
    int lib = media_session_status()->queue == 0;
    snprintf(cmd, sizeof(cmd), "QMOVE %d %d", from, to);
    if (music_client_cmd(cmd, resp, sizeof(resp)) != 0 || strncmp(resp, "OK", 2) != 0) return -1;
    if ((!lib || list_from_library() == 0) && g_list && from < g_list_n && to < g_list_n) {
        int t = g_list[from];
        if (from < to) memmove(g_list + from, g_list + from + 1, (size_t)(to - from) * sizeof(int));
        else memmove(g_list + to + 1, g_list + to, (size_t)(from - to) * sizeof(int));
        g_list[to] = t;
    }
    media_session_sync();
    return 0;
}

int media_queue_remove(int pos) {
    char cmd[32], resp[32] = "";
    int lib = media_session_status()->queue == 0;
    snprintf(cmd, sizeof(cmd), "QRM %d", pos);
    if (music_client_cmd(cmd, resp, sizeof(resp)) != 0 || strncmp(resp, "OK", 2) != 0) return -1;
    if ((!lib || list_from_library() == 0) && g_list && pos < g_list_n) {
        memmove(g_list + pos, g_list + pos + 1, (size_t)(g_list_n - pos - 1) * sizeof(int));
        g_list_n--;
    }
    media_session_sync();
    return 0;
}

/* Play next / add to queue (the song sheet): QADD puts a library song into the
 * list that plays without touching the current one. Nothing loaded: it plays. */
int media_queue_add(int lib_idx, int next) {
    const music_status_t *st = media_session_status();
    int n = 0;
    media_session_tracks(&n);
    if (lib_idx < 0 || lib_idx >= n) return -1;
    if (!st->title[0]) { media_session_play_list(&lib_idx, 1, 0); return 0; }
    /* play next: -1 = after the item the daemon plays now (this status may be ~400 ms old) */
    int lib = st->queue == 0, list = st->queue == 2, pos = next ? -1 : st->count;
    char cmd[40], resp[32] = "";
    snprintf(cmd, sizeof(cmd), "QADD %d %d", pos, lib_idx);
    if (music_client_cmd(cmd, resp, sizeof(resp)) != 0 || strncmp(resp, "OK", 2) != 0) return -1;
    int at = -1;
    if (sscanf(resp + 2, "%d", &at) == 1) pos = at;   /* "OK <pos>": where it went */
    if (pos >= 0 && (list || (lib && list_from_library() == 0)) && g_list && pos <= g_list_n) {   /* the playing marker's map */
        int *g = realloc(g_list, (size_t)(g_list_n + 1) * sizeof(int));
        if (g) {
            g_list = g;
            memmove(g_list + pos + 1, g_list + pos, (size_t)(g_list_n - pos) * sizeof(int));
            g_list[pos] = lib_idx;
            g_list_n++;
        }
    }
    media_session_sync();
    return 0;
}

/* Up Next's "clear": QCLEAR keeps only the item that plays (paused stays paused). */
int media_queue_clear(void) {
    char resp[32] = "";
    int q = media_session_status()->queue, cur = media_session_status()->index;
    if (music_client_cmd("QCLEAR", resp, sizeof(resp)) != 0 || strncmp(resp, "OK", 2) != 0) return -1;
    if ((q == 2 || (q == 0 && list_from_library() == 0)) && g_list && cur >= 0 && cur < g_list_n) {
        g_list[0] = g_list[cur];
        g_list_n = 1;
    }
    media_session_sync();
    return 0;
}
