/* SPDX-License-Identifier: AGPL-3.0-only */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "music_client.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

const char *music_sock_path(void) {
    const char *env = getenv("POCKET_MUSIC_SOCK");
    return (env && env[0]) ? env : POCKET_MUSIC_SOCK_DEFAULT;
}

/* Connected socket with 1 s send/receive timeouts: a stuck daemon cannot
 * freeze the caller (the UI render thread) forever. */
static int connect_daemon(const char *cmd) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct timeval tv = {1, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", music_sock_path());
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) { close(fd); return -1; }
    size_t len = strlen(cmd), off = 0;
    while (off < len) {
        ssize_t w = write(fd, cmd + off, len - off);
        if (w <= 0) { close(fd); return -1; }
        off += (size_t)w;
    }
    if (write(fd, "\n", 1) != 1) { close(fd); return -1; }
    return fd;
}

char *music_client_cmd_alloc(const char *cmd, size_t *out_len) {
    int fd = connect_daemon(cmd);
    if (fd < 0) return NULL;
    size_t cap = 4096, total = 0;
    char *buf = malloc(cap);
    while (buf) {
        if (total + 1 >= cap) {
            char *n = realloc(buf, cap * 2);
            if (!n) break;
            buf = n; cap *= 2;
        }
        ssize_t n = read(fd, buf + total, cap - 1 - total);
        if (n <= 0) break;
        total += (size_t)n;
    }
    close(fd);
    if (!buf) return NULL;
    buf[total] = '\0';
    if (out_len) *out_len = total;
    return buf;
}

static int client_cmd(const char *cmd, char *resp, size_t resp_cap) {
    if (resp && resp_cap > 0) {
        int fd = connect_daemon(cmd);
        if (fd < 0) return -1;
        size_t total = 0;
        ssize_t n;
        while (total + 1 < resp_cap && (n = read(fd, resp + total, resp_cap - 1 - total)) > 0) total += (size_t)n;
        resp[total] = '\0';
        close(fd);
        return 0;
    }
    int fd = connect_daemon(cmd);
    if (fd < 0) return -1;
    close(fd);
    return 0;
}

int music_client_cmd(const char *cmd, char *resp, size_t resp_cap) {
    /* HUSH came with the browser output. A daemon from before it answers with its status instead of
     * OK and plays on: PAUSE is the same there, as the sound can only be here. */
    if (strcmp(cmd, "HUSH") == 0) {
        char r[16] = "";
        int rc = client_cmd(cmd, r, sizeof(r));
        if (rc != 0 || strncmp(r, "OK", 2) != 0) return client_cmd("PAUSE", resp, resp_cap);
        if (resp && resp_cap > 0) snprintf(resp, resp_cap, "%s", r);
        return 0;
    }
    return client_cmd(cmd, resp, resp_cap);
}

/* "|key=" in the numbers part of a STATUS line (before "|title="). */
static const char *field(const char *b, const char *end, const char *key) {
    char k[16];
    int n = snprintf(k, sizeof(k), "|%s=", key);
    const char *p = strstr(b, k);
    return p && p < end ? p + n : NULL;
}

int music_client_status(music_status_t *out) {
    char buf[1200];
    if (music_client_cmd("STATUS", buf, sizeof(buf)) < 0) return -1;
    memset(out, 0, sizeof(*out));
    buf[strcspn(buf, "\r\n")] = '\0';
    const char *title = strstr(buf, "|title="), *p;
    if (strncmp(buf, "playing=", 8) != 0 || !title) return -1;
    out->playing = atoi(buf + 8);
    out->shuffle = out->repeat = -1;
    struct { const char *k; int *v; } f[] = {
        {"idx", &out->index}, {"count", &out->count}, {"pos", &out->pos_sec}, {"dur", &out->dur_sec}, {"vol", &out->volume},
        {"q", &out->queue}, {"gen", &out->gen}, {"more", &out->more}, {"kind", &out->kind}, {"vseq", &out->vseq}, {"miss", &out->miss},
        {"out", &out->out}, {"oerr", &out->out_err}, {"olost", &out->out_lost},
        {"ovol", &out->out_vol}, {"shuf", &out->shuffle}, {"rep", &out->repeat}};
    for (size_t i = 0; i < sizeof(f) / sizeof(f[0]); ++i) if ((p = field(buf, title, f[i].k))) *f[i].v = atoi(p);
    if ((p = field(buf, title, "oname"))) snprintf(out->out_name, sizeof(out->out_name), "%.*s", (int)(title - p), p);
    const char *artist = NULL;
    for (const char *q = title; (q = strstr(q + 1, "|artist=")); ) artist = q;   /* a title may hold a '|' */
    if (!artist) return -1;
    snprintf(out->title, sizeof(out->title), "%.*s", (int)(artist - title - 7), title + 7);
    snprintf(out->artist, sizeof(out->artist), "%s", artist + 8);
    return 0;
}

int music_client_list(music_track_t *tracks, int max_tracks) { return music_client_list_cmd("LIST", tracks, max_tracks); }

/* Copies field [s, e) of a reply line into dst. */
static void cut(char *dst, size_t cap, const char *s, const char *e) {
    size_t n = (size_t)(e - s);
    if (n >= cap) n = cap - 1;
    memcpy(dst, s, n);
    dst[n] = '\0';
}

/* One reply line: dur|title|artist|album|folder|liked|track|disc|year|albumartist|video.
 * Fields may be empty; title is never empty; older daemons send fewer fields. */
static int parse_track(const char *line, music_track_t *t) {
    memset(t, 0, sizeof(*t));
    const char *f[11];
    int n = 0;
    f[n++] = line;
    for (const char *c = line; *c && n < 11; ++c) if (*c == '|') f[n++] = c + 1;
    if (n < 2) return -1;
    const char *end = line + strlen(line);
#define FEND(i) ((i) + 1 < n ? f[(i) + 1] - 1 : end)
    t->dur_sec = atoi(f[0]);
    cut(t->title, sizeof(t->title), f[1], FEND(1));
    if (n > 2) cut(t->artist, sizeof(t->artist), f[2], FEND(2));
    if (n > 3) cut(t->album, sizeof(t->album), f[3], FEND(3));
    if (n > 4) cut(t->folder, sizeof(t->folder), f[4], FEND(4));
    if (n > 5) t->liked = atoi(f[5]) ? 1 : 0;
    if (n > 6) t->track = atoi(f[6]);
    if (n > 7) t->disc = atoi(f[7]);
    if (n > 8) t->year = atoi(f[8]);
    if (n > 9) cut(t->albumartist, sizeof(t->albumartist), f[9], FEND(9));
    if (n > 10) t->video = atoi(f[10]) ? 1 : 0;
#undef FEND
    return t->title[0] ? 0 : -1;
}

int music_client_path(int gen, char kind, int idx, char *out, size_t cap) {
    char cmd[64], resp[1100];
    snprintf(cmd, sizeof(cmd), "PATH %d %c %d", gen, kind, idx);
    if (!cap || music_client_cmd(cmd, resp, sizeof(resp)) != 0 || strncmp(resp, "OK ", 3) != 0) return -1;
    resp[strcspn(resp, "\r\n")] = '\0';
    if (!resp[3] || strlen(resp + 3) >= cap) return -1;
    snprintf(out, cap, "%s", resp + 3);
    return 0;
}

int music_client_list_alloc(const char *cmd, music_track_t **out) {
    *out = NULL;
    char *buf = music_client_cmd_alloc(cmd, NULL);
    if (!buf) return -1;
    int lines = 0;
    for (const char *c = buf; *c; ++c) if (*c == '\n') lines++;
    if (lines > POCKET_MUSIC_MAX_TRACKS) lines = POCKET_MUSIC_MAX_TRACKS;
    music_track_t *tr = lines > 0 ? malloc((size_t)lines * sizeof(music_track_t)) : NULL;
    int count = 0;
    char *saveptr = NULL;
    for (char *line = strtok_r(buf, "\n", &saveptr); tr && line && count < lines; line = strtok_r(NULL, "\n", &saveptr))
        if (parse_track(line, &tr[count]) == 0) count++;
    free(buf);
    *out = tr;
    return count;
}

int music_client_list_cmd(const char *cmd, music_track_t *tracks, int max_tracks) {
    music_track_t *all = NULL;
    int n = music_client_list_alloc(cmd, &all);
    if (n < 0) return -1;
    if (n > max_tracks) n = max_tracks;
    if (n > 0) memcpy(tracks, all, (size_t)n * sizeof(music_track_t));
    free(all);
    return n;
}
