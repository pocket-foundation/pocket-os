/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* INFO for the info sheet (music_info.h). */
#include "music_info.h"
#include "music_tags.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct { char *b; size_t cap, len; } wr_t;

static void put(wr_t *w, const char *fmt, ...) {
    if (w->len + 1 >= w->cap) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(w->b + w->len, w->cap - w->len, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    w->len += (size_t)n < w->cap - w->len ? (size_t)n : w->cap - w->len - 1;
}

static void put_str(wr_t *w, const char *key, const char *v) {
    if (!v || !v[0]) return;
    char clean[640];
    size_t i = 0;
    for (; v[i] && i + 1 < sizeof(clean); ++i) clean[i] = (v[i] == '\n' || v[i] == '\r') ? ' ' : v[i];
    clean[i] = '\0';
    put(w, "%s=%s\n", key, clean);
}

/* ID3v1 genre numbers (0-79, the original list; Winamp's extensions are rare). */
static const char *const k_genres[80] = {
    "Blues", "Classic Rock", "Country", "Dance", "Disco", "Funk", "Grunge", "Hip-Hop", "Jazz", "Metal",
    "New Age", "Oldies", "Other", "Pop", "R&B", "Rap", "Reggae", "Rock", "Techno", "Industrial",
    "Alternative", "Ska", "Death Metal", "Pranks", "Soundtrack", "Euro-Techno", "Ambient", "Trip-Hop", "Vocal",
    "Jazz+Funk", "Fusion", "Trance", "Classical", "Instrumental", "Acid", "House", "Game", "Sound Clip",
    "Gospel", "Noise", "Alternative Rock", "Bass", "Soul", "Punk", "Space", "Meditative", "Instrumental Pop",
    "Instrumental Rock", "Ethnic", "Gothic", "Darkwave", "Techno-Industrial", "Electronic", "Pop-Folk",
    "Eurodance", "Dream", "Southern Rock", "Comedy", "Cult", "Gangsta", "Top 40", "Christian Rap", "Pop/Funk",
    "Jungle", "Native American", "Cabaret", "New Wave", "Psychedelic", "Rave", "Showtunes", "Trailer",
    "Lo-Fi", "Tribal", "Acid Punk", "Acid Jazz", "Polka", "Retro", "Musical", "Rock & Roll", "Hard Rock"};

/* "(17)", "17" -> "Rock"; "(17)Rock" -> "Rock"; anything else as tagged. */
static const char *genre_name(const char *g) {
    const char *p = g;
    if (*p == '(') p++;
    if (!isdigit((unsigned char)*p)) return g;
    int n = atoi(p);
    while (isdigit((unsigned char)*p)) p++;
    if (*p == ')') p++;
    if (*p) return p;   /* refinement text after the number */
    return (n >= 0 && n < 80) ? k_genres[n] : g;
}

size_t minfo_format(const char *path, char *out, size_t cap) {
    wr_t w = {out, cap, 0};
    if (!out || cap == 0) return 0;
    out[0] = '\0';
    put(&w, "INFO\n");
    if (!path || !path[0]) return w.len;
    put_str(&w, "path", path);
    struct stat st;
    int64_t size = stat(path, &st) == 0 ? (int64_t)st.st_size : 0;
    if (size > 0) put(&w, "size=%lld\n", (long long)size);
    mtag_t *t = calloc(1, sizeof(*t));
    if (!t) return w.len;
    if (mtag_read(path, t) == 0) {
        put_str(&w, "title", t->title);
        put_str(&w, "artist", t->artist);
        put_str(&w, "album", t->album);
        put_str(&w, "albumartist", t->albumartist);
        if (t->genre[0]) put_str(&w, "genre", genre_name(t->genre));
        if (t->track) put(&w, "track=%d\n", t->track);
        if (t->disc) put(&w, "disc=%d\n", t->disc);
        if (t->year) put(&w, "year=%d\n", t->year);
        if (t->dur_sec) put(&w, "dur=%d\n", t->dur_sec);
        put_str(&w, "codec", t->codec);
        if (t->rate) put(&w, "rate=%d\n", t->rate);
        if (t->bits) put(&w, "bits=%d\n", t->bits);
        if (t->channels) put(&w, "ch=%d\n", t->channels);
        if (t->kbps) put(&w, "kbps=%d\n", t->kbps);
        else if (size > 0 && t->dur_sec > 0) put(&w, "kbps=%lld\nkbps_avg=1\n", (long long)(size * 8 / t->dur_sec / 1000));
        if (t->rg_flags & MTAG_RG_TRACK) put(&w, "rg_track=%d\n", t->rg_track_cdb);
        if (t->rg_flags & MTAG_RG_ALBUM) put(&w, "rg_album=%d\n", t->rg_album_cdb);
        if (t->rg_flags & MTAG_RG_TPEAK) put(&w, "rg_tpeak=%d\n", t->rg_track_pk);
        if (t->rg_flags & MTAG_RG_APEAK) put(&w, "rg_apeak=%d\n", t->rg_album_pk);
    }
    free(t);
    return w.len;
}
