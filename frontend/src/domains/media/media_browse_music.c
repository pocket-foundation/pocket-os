/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L   /* strcasecmp */
/* Music library lists from tags: songs A-Z, albums keyed by album + album
 * artist, artists by album artist (else artist), playlists; album tracks in
 * disc / track order (tag, else the file name's number), then title. Built
 * only when the view is invalidated (n log n), never per frame. */
#include "domains/media/media_browse_priv.h"
#include "core/fsx.h"
#include "domains/media/media_session.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

const char *mb_artist_of(const music_track_t *t) { return t->albumartist[0] ? t->albumartist : t->artist; }

/* Raw grouping keys of a track for a tab: albums (album, album artist), artists (artist, ""). */
static void keys(const music_track_t *t, int tab, const char **k1, const char **k2) {
    if (tab == MTAB_ALBUMS) { *k1 = t->album; *k2 = t->albumartist; }
    else { *k1 = mb_artist_of(t); *k2 = ""; }
}

/* Case-insensitive, unknown ("") last. */
static int cmp_key(const char *a, const char *b) {
    if (!a[0] || !b[0]) return (a[0] ? -1 : 0) + (b[0] ? 1 : 0);
    return strcasecmp(a, b);
}

static const music_track_t *g_tr;
static int g_tab;

static int cmp_group(const void *a, const void *b) {
    int ia = *(const int *)a, ib = *(const int *)b;
    const char *a1, *a2, *b1, *b2;
    if (g_tab == MTAB_SONGS) {   /* letter rail buckets A..Z, then '#' (digits, symbols, CJK, ...) */
        char la = media_browse_letter(g_tr[ia].title), lb = media_browse_letter(g_tr[ib].title);
        int c = la == lb ? strcasecmp(g_tr[ia].title, g_tr[ib].title) : la == '#' ? 1 : lb == '#' ? -1 : la - lb;
        return c ? c : ia - ib;
    }
    keys(&g_tr[ia], g_tab, &a1, &a2);
    keys(&g_tr[ib], g_tab, &b1, &b2);
    int c = cmp_key(a1, b1);
    if (!c) c = strcasecmp(a2, b2);
    return c ? c : ia - ib;
}

static int num_cmp(int x, int y) { return (x == y) ? 0 : (x && y) ? x - y : (x ? -1 : 1); }   /* unknown (0) last */

/* Album: disc, track, title. Artist: album first. */
static int cmp_album_order(const void *a, const void *b) {
    const music_track_t *x = &g_tr[*(const int *)a], *y = &g_tr[*(const int *)b];
    int c = (g_tab == MTAB_ARTISTS) ? cmp_key(x->album, y->album) : 0;
    if (!c) c = num_cmp(x->disc, y->disc);
    if (!c) c = num_cmp(x->track, y->track);
    if (!c) c = strcasecmp(x->title, y->title);
    return c ? c : *(const int *)a - *(const int *)b;
}

void mb_group_keys(int tab, const browse_group_t *g, char *k1, char *k2, size_t cap) {
    int n = 0;
    const music_track_t *tr = media_session_tracks(&n);
    const char *a = "", *b = "";
    if (g->first >= 0 && g->first < n) keys(&tr[g->first], tab, &a, &b);
    str_copy(k1, cap, a);
    str_copy(k2, cap, b);
}

int mb_groups(browse_view_t *v, int tab) {
    int tcnt = 0;
    const music_track_t *tr = media_session_tracks(&tcnt);
    browse_group_t *groups = v->groups;
    if (tab == MTAB_PLAYLISTS) {
        int liked = 0, n = PLG_FIRST;
        for (int i = 0; i < tcnt; ++i) liked += tr[i].liked ? 1 : 0;
        str_copy(groups[PLG_NEW].name, 128, "New playlist\xE2\x80\xA6");
        groups[PLG_NEW].count = -1; groups[PLG_NEW].first = -1;
        str_copy(groups[PLG_NEW].sub, 128, "Name it, then add songs with Y");
        str_copy(groups[PLG_LIKED].name, 128, "Liked songs");
        groups[PLG_LIKED].count = liked; groups[PLG_LIKED].first = -1; groups[PLG_LIKED].sub[0] = '\0';
        for (int k = 0; k < media_playlist_count() && n < MAX_GROUPS; ++k, ++n) {
            str_copy(groups[n].name, 128, media_playlist_name(k));
            const int *pl = media_playlist_tracks(k, &groups[n].count);
            groups[n].first = -1;
            for (int i = 0; i < groups[n].count && groups[n].first < 0; ++i) if (pl[i] >= 0 && pl[i] < tcnt) groups[n].first = pl[i];
            groups[n].sub[0] = '\0';
        }
        return n;
    }
    int *ord = v->map;
    for (int i = 0; i < tcnt; ++i) ord[i] = i;
    g_tr = tr; g_tab = tab;
    if (tcnt > 1) qsort(ord, (size_t)tcnt, sizeof(int), cmp_group);
    int gcnt = 0;
    const char *p1 = NULL, *p2 = NULL;
    for (int i = 0; i < tcnt; ++i) {
        const music_track_t *t = &tr[ord[i]];
        const char *k1, *k2;
        keys(t, tab, &k1, &k2);
        if (gcnt > 0 && strcasecmp(p1, k1) == 0 && strcasecmp(p2, k2) == 0) { groups[gcnt - 1].count++; continue; }
        if (gcnt >= MAX_GROUPS) break;
        browse_group_t *g = &groups[gcnt++];
        str_copy(g->name, 128, k1[0] ? k1 : (tab == MTAB_ALBUMS ? "Unknown album" : "Unknown artist"));
        const char *who = tab == MTAB_ALBUMS ? mb_artist_of(t) : "";
        str_copy(g->sub, 128, (tab == MTAB_ALBUMS && !who[0]) ? "Unknown artist" : who);
        g->count = 1;
        g->first = ord[i];
        p1 = k1; p2 = k2;
    }
    return gcnt;
}

int mb_row_pos(const browse_view_t *v, int row) {
    int f = v ? v->move_from : -1, a = v ? v->move_at : -1;
    if (f < 0 || f == a) return row;
    if (row == a) return f;
    if (f < a && row >= f && row < a) return row + 1;
    if (a < f && row > a && row <= f) return row - 1;
    return row;
}

char *mb_src_of(const int *idx, int n) {
    size_t cap = (size_t)n * 7 + 8, off = 2;
    char *s = malloc(cap);
    if (!s) return NULL;
    memcpy(s, "i:", 3);
    for (int i = 0; i < n; ++i)
        if (idx[i] >= 0) off += (size_t)snprintf(s + off, cap - off, off > 2 ? ",%d" : "%d", idx[i]);
    if (off == 2) { free(s); return NULL; }
    return s;
}

int mb_tracks(const browse_view_t *v, int *map, int tab, int grp, const char *k1, const char *k2) {
    int tcnt = 0, n = 0;
    const music_track_t *tr = media_session_tracks(&tcnt);
    g_tr = tr; g_tab = tab;
    if (tab == MTAB_SONGS) {
        for (int i = 0; i < tcnt; ++i) map[n++] = i;
        if (n > 1) qsort(map, (size_t)n, sizeof(int), cmp_group);
        return n;
    }
    if (tab == MTAB_PLAYLISTS) {
        if (grp == PLG_LIKED) { for (int i = 0; i < tcnt; ++i) if (tr[i].liked) map[n++] = i; return n; }
        int pn = 0;
        const int *pl = media_playlist_tracks(grp - PLG_FIRST, &pn);
        if (pn > POCKET_MUSIC_MAX_TRACKS) pn = POCKET_MUSIC_MAX_TRACKS;
        for (; n < pn; ++n) {   /* every item: unavailable -1, a video -2 - its position */
            int pos = mb_row_pos(v, n), li = pl[pos];
            map[n] = (li >= 0 && li < tcnt) ? li : li == -2 ? -2 - pos : -1;
        }
        return n;
    }
    for (int i = 0; i < tcnt; ++i) {
        const char *a, *b;
        keys(&tr[i], tab, &a, &b);
        if (strcasecmp(a, k1) == 0 && strcasecmp(b, k2) == 0) map[n++] = i;
    }
    if (n > 1) qsort(map, (size_t)n, sizeof(int), cmp_album_order);
    return n;
}
