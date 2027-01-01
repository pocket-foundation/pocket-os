/* SPDX-License-Identifier: AGPL-3.0-only */
/* The tile at the left of the library in the new Console UI: the picture, name and facts of what the cursor is on, and
 * a skyline in dots (each song as tall as it is long). Sums over an album, artist or playlist are made when the cursor
 * or the library changes, never per frame. */
#define _POSIX_C_SOURCE 200809L   /* strcasecmp */
#include "domains/media/media_dots.h"
#include "domains/media/media_library.h"
#include "core/ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define SKY 22
#define TALL 400   /* seconds of the highest column */

/* What is known about the open or chosen album, artist or playlist. */
typedef struct {
    unsigned key; int gen, cnt, ok;
    int songs, videos, secs, year, albums, first, sky[SKY], nsky, max;
    char artist[128];
} facts_t;

static void sum(facts_t *f, const int *map, int cnt, int by_album) {
    int n = 0, per[SKY] = {0}, rep[SKY] = {0}, nrep = 0, more = 0, same = 1;
    const music_track_t *tr = media_session_tracks(&n);
    f->first = -2;
    for (int i = 0; i < cnt; ++i) {
        int li = map[i], a = 0;
        if (li <= -2) { f->videos++; continue; }
        if (li < 0 || li >= n) continue;
        const music_track_t *t = &tr[li];
        if (f->first < 0) f->first = li;
        if (!by_album && f->nsky < SKY) f->sky[f->nsky++] = t->dur_sec > 0 ? t->dur_sec : 1;
        f->songs++; f->secs += t->dur_sec > 0 ? t->dur_sec : 0;
        if (t->year > f->year) f->year = t->year;
        if (f->songs == 1) snprintf(f->artist, sizeof(f->artist), "%s", mb_artist_of(t));
        else if (same && strcasecmp(f->artist, mb_artist_of(t)) != 0) same = 0;
        while (a < nrep && (strcasecmp(tr[rep[a]].album, t->album) != 0 || strcasecmp(tr[rep[a]].albumartist, t->albumartist) != 0)) ++a;
        if (a == nrep && nrep < SKY) rep[nrep++] = li;
        else if (a == nrep) { more = 1; continue; }
        per[a]++;
    }
    f->albums = more ? 0 : nrep;   /* 0: too many to count here */
    f->max = by_album ? 20 : TALL;
    if (by_album) { f->nsky = nrep; memcpy(f->sky, per, sizeof(per)); }
    if (!same) f->artist[0] = '\0';
}

static const facts_t *facts(const browse_view_t *v) {
    static facts_t f = {.gen = -1};
    int gen = media_session_status()->gen, row = *v->sel, drill = v->drill_name != NULL;
    unsigned key = media_seed(drill ? v->drill_name : v->groups[row].name) ^ media_seed(drill ? "" : v->groups[row].sub) ^ ((unsigned)v->tab << 28) ^ (unsigned)drill;
    if (f.ok && f.key == key && f.gen == gen && f.cnt == v->cnt) return &f;
    memset(&f, 0, sizeof(f));
    f.ok = 1; f.key = key; f.gen = gen; f.cnt = v->cnt; f.first = -2;
    if (drill) { sum(&f, v->map, v->cnt, v->tab == MTAB_ARTISTS); return &f; }
    int *map = malloc(sizeof(int) * POCKET_MUSIC_MAX_TRACKS);
    if (!map) return &f;
    char k1[128], k2[128];
    mb_group_keys(v->tab, &v->groups[row], k1, k2, sizeof(k1));
    sum(&f, map, mb_tracks(NULL, map, v->tab, row, k1, k2), v->tab == MTAB_ARTISTS);
    free(map);
    return &f;
}

static void songs_line(const facts_t *f, char *b, size_t cap) {
    int items = f->songs + f->videos;
    snprintf(b, cap, "%d %s", items, f->videos ? (items == 1 ? "item" : "items") : items == 1 ? "song" : "songs");
}
static void songs_long(const facts_t *f, char *b, size_t cap) {   /* "9 songs, 31 min" */
    songs_line(f, b, cap);
    size_t l = strlen(b);
    if (f->secs > 0 && l + 4 < cap) { snprintf(b + l, cap - l, ", "); md_long(f->secs, b + l + 2, cap - l - 2); }
}

/* Name, up to three strong and quiet lines, and the skyline in the room that is left. */
static void words(const dk_t *k, const char *title, const char *strong, const char *const quiet[3], const int *sky, int nsky, int max, int at) {
    int y = 376, st = ui_px(20) > 24 ? 24 : ui_px(20), qt = ui_px(19) > 24 ? 24 : ui_px(19);
    int most = kb_wrap(NULL, k->f, title, 0, 0, 276, 26, 30, 5, FONT_SEMIBOLD, k->th->text) > 3 ? 4 : 3;   /* a very long name: a line more, small */
    y += dk_title(k, title, 22, y - 4, 276, most > 3 ? 26 : 38, most > 3 ? 24 : 26, most, k->th->text) + 10;
    if (strong && strong[0]) y += kb_wrap(k->r, k->f, strong, 22, y, 276, st, st * 13 / 10, 2, FONT_SEMIBOLD, k->th->text) * (st * 13 / 10);
    for (int i = 0; i < 3; ++i) if (quiet[i] && quiet[i][0] && y < 640) {
        int two = i == 0 && y < 560 ? 2 : 1;
        y += kb_wrap(k->r, k->f, quiet[i], 22, y, 276, qt, qt * 14 / 10, two, FONT_MEDIUM, k->th->muted) * (qt * 14 / 10);
    }
    int rows = (int)((float)(676 - y) / 12.3f);
    if (rows > 8) rows = 8;
    if (nsky > 0 && rows >= 4) dk_sky(k, 20, 684 - (int)((float)rows * 12.3f), sky, nsky, max, rows, 12.3f, at);
}

void md_side(const dk_t *k, const browse_view_t *v) {
    const SDL_Rect pic = {20, 84, 272, 272};
    int n = 0, i = *v->sel;
    const music_track_t *tr = media_session_tracks(&n);
    char l1[160] = "", l2[160] = "", l3[96] = "";
    const char *quiet[3] = {l1, l2, l3};
    dk_tile(k, (SDL_Rect){6, 70, 308, 628});
    if (v->kind == BV_FILES) {
        const fentry_t *e = &v->entries[i];
        char name[256], *dot;
        snprintf(name, sizeof(name), "%s", e->kind == FE_UP ? "Parent folder" : e->name);
        if (e->kind == FE_FILE && (dot = strrchr(name, '.')) && dot != name) { kb_upper(l2, sizeof(l2), dot + 1); *dot = '\0'; }
        md_plate(k, e->kind == FE_FILE ? "note" : "folder", pic, DK_PIC_R, k->th->surface);
        words(k, name, e->kind == FE_UP ? "Go up one level" : e->kind == FE_DIR ? "Folder" : "Plays with its folder", quiet, NULL, 0, 0, -1);
        return;
    }
    if (v->kind == BV_GROUPS) {
        const browse_group_t *g = &v->groups[i];
        const facts_t *f = facts(v);
        if (g->count < 0) {
            md_plate(k, "plus", pic, DK_PIC_R, k->th->surface);
            words(k, "New playlist", "Name it, then fill it", quiet, NULL, 0, 0, -1);
            return;
        }
        int liked = v->tab == MTAB_PLAYLISTS && i == PLG_LIKED;
        if (liked || f->first < 0) md_plate(k, liked ? "heart" : "note", pic, DK_PIC_R, k->th->surface);
        else md_cover(k, f->first, pic, DK_PIC_R, k->th->surface);
        songs_long(f, l1, sizeof(l1));
        if (v->tab == MTAB_ALBUMS && f->year > 0) { snprintf(l2, sizeof(l2), "%.120s", l1); snprintf(l1, sizeof(l1), "%d, %.120s", f->year, l2); l2[0] = '\0'; }
        if (v->tab == MTAB_ARTISTS && f->albums > 0) { snprintf(l2, sizeof(l2), "%.120s", l1); snprintf(l1, sizeof(l1), "%d %s", f->albums, f->albums == 1 ? "album" : "albums"); }
        words(k, g->name, v->tab == MTAB_ALBUMS ? g->sub : NULL, quiet, f->sky, f->nsky, f->max, -1);
        return;
    }
    /* songs: the chosen one; in an open album its album */
    int li = v->map[i], album = v->drill_name && v->tab == MTAB_ALBUMS, sky[SKY], ns = 0, from = i - 10;
    if (from > v->cnt - SKY) from = v->cnt - SKY;
    if (from < 0) from = 0;
    for (int j = from; j < v->cnt && ns < SKY; ++j) sky[ns++] = v->map[j] >= 0 && v->map[j] < n && tr[v->map[j]].dur_sec > 0 ? tr[v->map[j]].dur_sec : 1;
    const facts_t *f = v->drill_name ? facts(v) : NULL;
    if (album) {
        md_cover(k, f->first, pic, DK_PIC_R, k->th->surface);
        songs_long(f, l2, sizeof(l2));
        if (f->year > 0) snprintf(l1, sizeof(l1), "%d, %.120s", f->year, l2); else snprintf(l1, sizeof(l1), "%s", l2);
        l2[0] = '\0';
        words(k, v->drill_name, f->artist[0] ? f->artist : "Various artists", quiet, sky, ns, TALL, i - from);
        return;
    }
    const music_track_t *t = li >= 0 && li < n ? &tr[li] : NULL;
    if (v->drill_name) { snprintf(l2, sizeof(l2), "%s", v->liked_list ? "Liked songs" : v->drill_name); songs_long(f, l3, sizeof(l3)); }
    if (!t) {
        md_plate(k, li <= -2 ? "tv" : "note", pic, DK_PIC_R, k->th->surface);
        words(k, media_playlist_missing(v->pl, mb_row_pos(v, i)), li <= -2 ? "Video" : "The file is gone", quiet, sky, ns, TALL, i - from);
        return;
    }
    md_cover(k, li, pic, DK_PIC_R, k->th->surface);
    if (!v->drill_name) snprintf(l1, sizeof(l1), "%s", t->album);
    if (v->tab == MTAB_ARTISTS && v->drill_name) snprintf(l1, sizeof(l1), "%s", t->album);
    words(k, t->title[0] ? t->title : "Untitled", v->tab == MTAB_ARTISTS && v->drill_name ? NULL : t->artist[0] ? t->artist : "Unknown artist", quiet, sky, ns, TALL, i - from);
}

/* ---- the chosen video, or the folder it is in ---- */

static void fmt_size(long long b, char *out, size_t cap) {
    if (b >= 1000LL * 1000 * 1000) snprintf(out, cap, "%.1f GB", (double)b / 1e9);
    else if (b >= 1000 * 1000) snprintf(out, cap, "%.0f MB", (double)b / 1e6);
    else snprintf(out, cap, "%.0f KB", (double)b / 1e3);
}

/* The library number and size of a file: looked up when the cursor moves. */
static int look(const char *path, const char **size) {
    static char was[768], sz[24];
    static int idx = -1, cnt = -1;
    if (strcmp(was, path) != 0 || cnt != media_video_count()) {
        struct stat st;
        snprintf(was, sizeof(was), "%s", path);
        cnt = media_video_count(); idx = -1; sz[0] = '\0';
        for (int i = 0; i < cnt && idx < 0; ++i) if (strcmp(media_lib_video_path(i), path) == 0) idx = i;
        if (path[0] && stat(path, &st) == 0) fmt_size((long long)st.st_size, sz, sizeof(sz));
    }
    *size = sz;
    return idx;
}

void md_side_video(const dk_t *k, const browse_view_t *v) {
    int i = *v->sel, x = 32, w = 456;
    dk_tile(k, (SDL_Rect){6, 70, 500, 628});
    char path[768], title[256], t[24], ext[16] = "", *dot;
    if (v->kind == BV_FILES) {
        const fentry_t *e = &v->entries[i];
        if (e->kind != FE_FILE) {
            dk_art(k, "folder", 256, 250, 9.6f);
            int h = dk_title(k, e->kind == FE_UP ? "Parent folder" : e->name, x, 446, w, 44, 28, 3, k->th->text);
            dk_text(k, e->kind == FE_UP ? "Go up one level" : "Folder", x, 446 + h + 12, w, 21, 1, FONT_MEDIUM, k->th->muted);
            return;
        }
        mb_jpath(path, sizeof(path), v->cwd ? v->cwd : "", e->name);
        snprintf(title, sizeof(title), "%s", e->name);
        if ((dot = strrchr(title, '.')) && dot != title) *dot = '\0';
    } else {
        snprintf(path, sizeof(path), "%s", media_lib_video_path(v->map[i]));
        snprintf(title, sizeof(title), "%s", media_video_title(v->map[i]));
    }
    if ((dot = strrchr(path, '.'))) kb_upper(ext, sizeof(ext), dot + 1);
    const char *size;
    int idx = look(path, &size), dur = idx >= 0 ? media_video_dur(idx) : 0, prog = idx >= 0 ? media_lib_video_prog(idx) : 0;
    int cur = idx >= 0 && media_session_video_active() && idx == media_prefs_get()->video_idx, px = ui_px(20);
    md_video(k, path, (SDL_Rect){12, 76, 488, 274}, DK_PIC_R, k->th->surface);
    int y = 366 + dk_title(k, title, x, 366, w, 46, 30, 3, k->th->text) + 20, tx = x;
    if (dur > 0) { media_fmt_short(dur, t, sizeof(t)); tx += font_draw(k->f, k->r, t, tx, kb_ty(y, px), px, FONT_MONO, k->th->muted) + 18; }
    if (ext[0]) tx += font_draw(k->f, k->r, ext, tx, kb_ty(y, px), px, FONT_SEMIBOLD, k->th->muted) + 18;
    font_draw(k->f, k->r, size, tx, kb_ty(y, px), px, FONT_MONO, k->th->muted);
    y += 24;
    int n = prog > 0 ? prog * 69 / 1000 : 0;
    if (prog > 0 && n < 1) n = 1;
    dots_field(k->r, 26, y, 23, 3, n, 20.4f, 0.78f, k->th->text, k->th->track);
    y += 62 + px;
    const char *say = cur && !media_session_now_stopped() ? md_state(0) : prog > 0 ? "Left at" : "Not started";
    tx = x + font_draw(k->f, k->r, say, x, kb_ty(y, px), px, FONT_MEDIUM, k->th->muted) + 14;
    if (prog > 0 && dur > 0 && !strcmp(say, "Left at")) {
        media_fmt_short((int)((long long)dur * prog / 1000), t, sizeof(t));
        font_draw(k->f, k->r, t, tx, kb_ty(y, px), px, FONT_MONO, k->th->text);
    }
}
