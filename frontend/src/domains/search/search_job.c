/* SPDX-License-Identifier: AGPL-3.0-only */
/* Index refresh worker and the query itself (search_index.h).
 *
 * sj_prepare() runs when Search opens: one short-lived thread checks every
 * disk source's stamp and rebuilds the stale ones, then exits. Nothing stays
 * resident and nothing runs while Search is closed. A query (UI thread, after
 * the 250 ms typing pause) streams the index files that exist, plus the music
 * library pocket-musicd already sent. Recent items get a ranking boost. */
#define _POSIX_C_SOURCE 200809L
#include "domains/search/search_job.h"
#include "domains/media/media_session.h"
#include "core/dev_mode.h"
#include "core/recents.h"
#include "core/set_index.h"
#include "core/wake.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static SDL_atomic_t g_running, g_gen, g_built[SK_COUNT];

static int disk_kind(int k) { return k != SK_MUSIC && k != SK_SETTING; }

static void refresh_all(void) {
    for (int k = 0; k < SK_COUNT; ++k) {
        if (!disk_kind(k)) continue;
        if (!si_fresh(k)) si_build(k);
        SDL_AtomicSet(&g_built[k], 1);
        SDL_AtomicAdd(&g_gen, 1);
    }
}

static int worker(void *arg) {
    (void)arg;
    refresh_all();
    SDL_AtomicSet(&g_running, 0);
    wake_ui();
    return 0;
}

void sj_prepare(void) {
    (void)si_dir();   /* resolve (and create) the index folder on the UI thread, once */
    if (dev_snapshot_active()) { refresh_all(); return; }   /* deterministic frames */
    if (!SDL_AtomicCAS(&g_running, 0, 1)) return;
    SDL_Thread *t = SDL_CreateThread(worker, "search-index", NULL);
    if (t) SDL_DetachThread(t);
    else { refresh_all(); SDL_AtomicSet(&g_running, 0); }
}

int      sj_indexing(void) { return SDL_AtomicGet(&g_running); }
unsigned sj_gen(void)      { return (unsigned)SDL_AtomicGet(&g_gen); }

static int cmp_u32(const void *a, const void *b) {
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y;
}

static void music_hits(const char *fq, si_top_t *top) {
    int n = 0;
    const music_track_t *tr = media_session_tracks(&n);
    const music_status_t *st = media_session_status();
    for (int i = 0; i < n; ++i) {
        char key[400];
        size_t k = si_fold(tr[i].title, key, sizeof(key));
        key[k++] = ' ';
        k += si_fold(tr[i].artist, key + k, sizeof(key) - k);
        if (k + 2 < sizeof(key)) { key[k++] = ' '; si_fold(tr[i].album, key + k, sizeof(key) - k); }
        int rank = si_rank(key, fq);
        if (!rank) continue;
        int now = st && st->title[0] && !strcmp(st->title, tr[i].title);
        si_hit_t h;
        memset(&h, 0, sizeof(h));
        h.kind = SK_MUSIC;
        h.ref = i;
        h.score = si_score(rank, now, strlen(tr[i].title));
        snprintf(h.name, sizeof(h.name), "%.95s", tr[i].title);
        if (tr[i].album[0]) snprintf(h.sub, sizeof(h.sub), "%.30s \xC2\xB7 %.29s", tr[i].artist, tr[i].album);
        else snprintf(h.sub, sizeof(h.sub), "%.63s", tr[i].artist);
        si_top_add(top, &h);
    }
}

static void setting_hits(const char *fq, si_top_t *top) {
    int at[SI_TOP], pts[SI_TOP], n = set_index_find(fq, at, pts, SI_TOP);
    for (int i = 0; i < n; ++i) {
        const set_index_row_t *s = set_index_at(at[i]);
        si_hit_t *h = &top->hits[i];
        h->kind = SK_SETTING;
        h->ref = s->id;
        h->score = si_score(pts[i] >= 9 ? 2 : 1, 0, strlen(s->name));
        snprintf(h->name, sizeof(h->name), "%s", s->name);
        snprintf(h->sub, sizeof(h->sub), "Settings \xC2\xB7 %s", s->cat);
    }
    top->n = top->total = n;
}

void sj_query(const char *query, si_top_t top[SK_COUNT]) {
    memset(top, 0, sizeof(si_top_t) * SK_COUNT);
    char fq[SI_QUERY * 2];
    si_fold(query, fq, sizeof(fq));
    size_t a = 0, b = strlen(fq);   /* trim spaces */
    while (fq[a] == ' ') ++a;
    while (b > a && fq[b - 1] == ' ') --b;
    fq[b] = '\0';
    if (!fq[a]) return;
    uint32_t boost[RECENTS_MAX];
    int nb = 0, rc = 0;
    const recent_item_t *rec = recents_list(&rc);
    for (int i = 0; i < rc && nb < RECENTS_MAX; ++i) if (rec[i].path[0]) boost[nb++] = si_hash(rec[i].path);
    qsort(boost, (size_t)nb, sizeof(uint32_t), cmp_u32);
    for (int k = 0; k < SK_COUNT; ++k) {
        if (k == SK_MUSIC) music_hits(fq + a, &top[k]);
        else if (k == SK_SETTING) setting_hits(fq + a, &top[k]);
        else si_scan(k, fq + a, boost, nb, &top[k]);
    }
    /* a file a typed source already lists (a game, a book...) is not repeated under files
     * (the files index leaves out video / book / photo roots already; this catches games) */
    si_top_t *ft = &top[SK_FILE];
    for (int i = 0; i < ft->n;) {
        int dup = 0;
        for (int k = 0; k < SK_FILE && !dup; ++k)
            for (int j = 0; j < top[k].n && !dup; ++j) dup = !strcmp(top[k].hits[j].path, ft->hits[i].path);
        if (!dup) { ++i; continue; }
        memmove(&ft->hits[i], &ft->hits[i + 1], (size_t)(ft->n - i - 1) * sizeof(si_hit_t));
        ft->n--; ft->total--;
    }
}
