/* SPDX-License-Identifier: AGPL-3.0-only */
/* System audio output route (core/audio_out.h, docs/bluetooth-audio.md). */
#define _POSIX_C_SOURCE 200809L   /* stat st_ino/st_mtim under -std=c11 */
#include "core/audio_out.h"
#include "core/dev_mode.h"
#include "music_client.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int  g_bt;
static char g_name[96];
static int  g_taken;
static int  g_seen;              /* a first poll happened */
static ino_t g_ino;
static long g_mtime_ns;
static Uint32 g_next_poll;

static const char *out_path(void) {
    static char p[256];
    if (!p[0]) {
        const char *run = getenv("POCKET_RUN_DIR");
        snprintf(p, sizeof(p), "%s/audio-out", (run && run[0]) ? run : "/run/pocketos");
    }
    return p;
}

/* audio-out: "bluetooth" / device name / bluealsa PCM path (pocket-bt-audio). */
static void load(void) {
    char kind[16] = "";
    g_bt = 0;
    g_name[0] = '\0';
    FILE *fp = fopen(out_path(), "r");
    if (!fp) return;
    if (fgets(kind, sizeof(kind), fp) && strncmp(kind, "bluetooth", 9) == 0) {
        g_bt = 1;
        if (fgets(g_name, sizeof(g_name), fp)) g_name[strcspn(g_name, "\r\n")] = '\0';
    }
    fclose(fp);
}

int audio_out_poll(void) {
    if (dev_snapshot_active()) return 0;
    Uint32 now = SDL_GetTicks();
    if (g_seen && now < g_next_poll) return 0;
    g_next_poll = now + 500u;
    struct stat st;
    int have = stat(out_path(), &st) == 0;
    ino_t ino = have ? st.st_ino : 0;
    long mt = have ? (long)st.st_mtim.tv_sec * 1000000000L + st.st_mtim.tv_nsec : 0;
    if (g_seen && ino == g_ino && mt == g_mtime_ns) return 0;
    int first = !g_seen, was_bt = g_bt;
    char was_name[96];
    snprintf(was_name, sizeof(was_name), "%s", g_name);
    g_seen = 1;
    g_ino = ino;
    g_mtime_ns = mt;
    load();
    if (first) return 0;   /* the state at UI start is not a change */
    return g_bt != was_bt || strcmp(g_name, was_name) != 0;
}

int audio_out_bt(void) { return g_bt; }
const char *audio_out_name(void) { return g_bt ? g_name : ""; }
int audio_out_taken(void) { return g_taken; }

void audio_out_take(void) {
    if (!g_bt || g_taken) return;
    if (music_client_cmd("RELEASE", NULL, 0) == 0) g_taken = 1;
}

void audio_out_give(void) {
    if (!g_taken) return;
    g_taken = 0;
    music_client_cmd("ACQUIRE", NULL, 0);
}

void audio_out_reopen_music(int resume) {
    if (g_taken) return;   /* a video or game owns the output; ACQUIRE comes later */
    music_status_t st;
    int playing = music_client_status(&st) == 0 && st.playing;
    /* RELEASE closes the PCM keeping track + position; ACQUIRE reopens it paused on
     * whatever "default" is now (the route file is read on every open). */
    if (music_client_cmd("RELEASE", NULL, 0) != 0) return;
    music_client_cmd("ACQUIRE", NULL, 0);
    if (resume && playing) music_client_cmd("PLAY", NULL, 0);
}
