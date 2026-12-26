/* SPDX-License-Identifier: AGPL-3.0-only */
/* Playing in a browser: the place, the clock and who it is (remote_out.h). */
#define _POSIX_C_SOURCE 200809L
#include "remote_out.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define AHEAD_MAX    6.0    /* the clock runs on this long after a report, then waits for the next */

static struct {
    int    on, seq, err;
    char   id[40], name[64];
    int    trk, next;       /* the caller's track ids */
    double pos, len, at;    /* place, length, and when (monotonic s) it was told */
    int    run, moving, ended;
    int    up;              /* it told that it plays, or waits paused, since it is the output */
    double seen, asked;     /* last report; last time it was asked to play */
} R;
static int g_vol = 80;
static double g_lost_playing = 12.0;   /* s without a word; the browser reports every 4 s while it plays */
static double g_lost_paused  = 90.0;   /* a page in the background is let run once a minute */

static double now_s(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static void clean(char *dst, size_t cap, const char *src) {
    size_t n = 0;
    for (; *src && n + 1 < cap; ++src) dst[n++] = (*src == '|' || (unsigned char)*src < 32) ? ' ' : *src;
    while (n && ((unsigned char)dst[n - 1] & 0xC0) == 0x80 && *src) --n;   /* not half a character */
    dst[n] = '\0';
}

void remote_seed(int seq) {
    const char *t = getenv("POCKET_MUSIC_SILENCE");   /* "<playing>,<paused>" in seconds: shorter in tests */
    double a, b;
    if (t && sscanf(t, "%lf,%lf", &a, &b) == 2 && a > 0.0 && b > 0.0) { g_lost_playing = a; g_lost_paused = b; }
    R.seq = seq;
}
void remote_keep_seq(int seq) { R.seq = seq; }
int  remote_vol(void) { return g_vol; }
void remote_set_vol(int v) { g_vol = v < 0 ? 0 : v > 100 ? 100 : v; }
void remote_rename(const char *name) { if (name && name[0]) clean(R.name, sizeof(R.name), name); }

int remote_on(void) { return R.on; }
const char *remote_id(void) { return R.on ? R.id : ""; }
const char *remote_name(void) { return R.on ? R.name : ""; }
int remote_seq(void) { return R.seq; }
int remote_up(void) { return R.on && R.up; }
int remote_err(void) { return R.on ? R.err : 0; }
double remote_last_pos(void) { return R.pos; }

void remote_begin(const char *id, const char *name) {
    int seq = R.seq;
    memset(&R, 0, sizeof(R));
    R.on = 1;
    R.seq = seq + 1;
    clean(R.id, sizeof(R.id), id);
    clean(R.name, sizeof(R.name), name && name[0] ? name : "a browser");
    R.seen = R.asked = now_s();
}

void remote_end(void) { R.on = 0; R.seq++; }

int remote_lost(int playing) {
    if (!R.on) return 0;
    double last = R.asked > R.seen ? R.asked : R.seen;
    return now_s() - last > (playing ? g_lost_playing : g_lost_paused);
}

int remote_report(const char *id, int seq, double pos, double len, const char *state) {
    if (!R.on || strcmp(id, R.id) != 0) return -1;
    R.seen = now_s();
    if (seq != R.seq || !R.trk) return 0;   /* about something that is over */
    if (pos < 0.0) pos = 0.0;
    if (len > 0.5) R.len = len;
    if (R.len > 0.0 && pos > R.len) pos = R.len;
    R.at = R.seen;
    R.moving = 0;
    if (strcmp(state, "playing") == 0 || strcmp(state, "paused") == 0) R.up = 1;
    if (strcmp(state, "ended") == 0) {
        R.err = ROUT_OK;
        if (R.next) {   /* it already goes on with the armed one */
            R.trk = R.next; R.next = 0;
            R.pos = R.len = 0.0;
            R.moving = 1;
            R.seq++;
        } else { R.pos = R.len > 0.0 ? R.len : pos; R.ended = 1; }
        return 0;
    }
    R.pos = pos;
    if (strcmp(state, "playing") == 0) { R.moving = 1; R.err = ROUT_OK; }   /* a reason stays until it plays, or is asked again */
    else if (strcmp(state, "blocked") == 0) R.err = ROUT_BLOCKED;
    else if (strcmp(state, "failed") == 0) R.err = ROUT_FAILED;
    return 0;
}

void remote_load(int id, double pos, int run) {
    R.trk = id; R.next = 0;
    R.pos = pos > 0.0 ? pos : 0.0;
    R.len = 0.0;
    R.ended = R.moving = 0;
    R.err = ROUT_OK;
    R.seq++;
    R.run = 0;
    remote_run(run);
}

int remote_arm(int id) { if (!R.trk || R.next) return -1; R.next = id; return 0; }
int remote_cancel_next(void) { int had = R.next != 0; R.next = 0; return had; }

void remote_run(int run) {
    if (run && R.run) { R.asked = now_s(); return; }   /* already: its clock runs on */
    if (!run && R.run) {   /* keep the place reached */
        player_state_t st;
        remote_state(&st);
        R.pos = st.pos;
    }
    R.run = run;
    R.moving = 0;          /* until the browser says so */
    R.at = now_s();
    if (run) { R.asked = R.at; R.err = ROUT_OK; }
}

void remote_seek(double pos) {
    R.pos = pos > 0.0 ? pos : 0.0;
    R.ended = R.moving = 0;
    R.at = now_s();
    if (R.run) R.asked = R.at;
    R.seq++;
}

void remote_stop(void) { R.trk = R.next = 0; R.pos = R.len = 0.0; R.run = R.moving = R.ended = 0; R.err = ROUT_OK; R.seq++; }
int  remote_loaded(void) { return R.trk != 0; }

void remote_state(player_state_t *st) {
    memset(st, 0, sizeof(*st));
    double d = R.run && R.moving ? now_s() - R.at : 0.0;
    st->id = R.trk;
    st->pos = R.pos + (d > AHEAD_MAX ? AHEAD_MAX : d);
    st->len = R.len;
    if (R.len > 0.0 && st->pos > R.len) st->pos = R.len;
    st->ended = R.ended;
    st->armed = R.next != 0;
}
