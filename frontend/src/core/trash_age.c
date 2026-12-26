/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* What leaves the trash for good (core/trash.h): the 30-day rule and the removing. An item to remove is first renamed to
 * <id>.gone, which takes it out of the list at once; a thread then deletes every .gone folder it finds, also those a
 * power cut left behind. It follows no links and never leaves the trash folder. */
#include "core/trash.h"
#include "core/clock.h"
#include "core/dev_mode.h"

#include <SDL.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define DAY 86400L
#define GONE ".gone"

static int read_only(void) { return dev_snapshot_active() && !getenv("POCKETOS_SNAPSHOT_STATES"); }

int trash_days_left(time_t when) {
    time_t now = clock_now();
    if (!clock_valid() || when < CLOCK_VALID_EPOCH || when > now + DAY) return -1;
    long d = TRASH_DAYS - (long)((now - when) / DAY);
    return d < 0 ? 0 : (int)d;
}

int trash_drop(const char *card, const trash_item_t *it) {
    if (read_only()) return 0;
    char tdir[TRASH_PATH], a[TRASH_PATH + 48], b[TRASH_PATH + 48];
    if (!it->id[0] || strchr(it->id, '/') || it->id[0] == '.') return -1;   /* a damaged list never points elsewhere */
    trash_dir(card, tdir, sizeof(tdir));
    snprintf(a, sizeof(a), "%s/%s", tdir, it->id);
    snprintf(b, sizeof(b), "%s/%s" GONE, tdir, it->id);
    return rename(a, b);
}

/* ---- the removing ---- */

static void rm_tree(const char *path, int depth) {
    struct stat st;
    if (depth > 64 || lstat(path, &st) != 0) return;
    if (!S_ISDIR(st.st_mode)) { unlink(path); return; }
    DIR *d = opendir(path);
    struct dirent *e;
    char *p = d ? malloc(4096) : NULL;
    while (p && (e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        if (snprintf(p, 4096, "%s/%s", path, e->d_name) < 4096) rm_tree(p, depth + 1);
    }
    free(p);
    if (d) closedir(d);
    rmdir(path);
}

static void purge_card(const char *card) {
    char tdir[TRASH_PATH], p[TRASH_PATH + TRASH_NAME + 2];
    trash_dir(card, tdir, sizeof(tdir));
    DIR *d = opendir(tdir);
    struct dirent *e;
    while (d && (e = readdir(d)) != NULL) {
        size_t n = strlen(e->d_name), g = strlen(GONE);
        if (n <= g || strcmp(e->d_name + n - g, GONE) != 0) continue;
        snprintf(p, sizeof(p), "%s/%s", tdir, e->d_name);
        rm_tree(p, 0);
    }
    if (d) closedir(d);
}

static SDL_atomic_t g_want, g_running;

static int purge_thread(void *u) {
    (void)u;
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
    do {
        while (SDL_AtomicSet(&g_want, 0)) for (int i = 0; i < 2; ++i) purge_card(trash_card(i));
        SDL_AtomicSet(&g_running, 0);
    } while (SDL_AtomicGet(&g_want) && SDL_AtomicCAS(&g_running, 0, 1));   /* asked again while it was ending */
    return 0;
}

void trash_purge(void) {
    if (read_only()) return;
    SDL_AtomicSet(&g_want, 1);
    if (!SDL_AtomicCAS(&g_running, 0, 1)) return;
    SDL_Thread *t = SDL_CreateThreadWithStackSize(purge_thread, "trash", 256 * 1024, NULL);
    if (t) SDL_DetachThread(t); else SDL_AtomicSet(&g_running, 0);
}

/* ---- the 30-day rule ---- */

/* <trash>/due holds when something was first seen too old; 0 = no such file. */
static time_t due_get(const char *path) {
    long long v = 0;
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    if (fscanf(f, "%lld", &v) != 1) v = 0;
    fclose(f);
    return (time_t)v;
}
static void due_set(const char *path, time_t t) {
    if (!t) { remove(path); return; }
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "%lld\n", (long long)t);
    fclose(f);
}

static void check_card(const char *card, time_t now) {
    trash_item_t *v;
    char due_path[TRASH_PATH + 8];
    int n = trash_load(card, &v), dated = 0, old = 0, w = 0;
    trash_dir(card, due_path, sizeof(due_path) - 8);
    strcat(due_path, "/due");
    for (int i = 0; i < n; ++i) {
        if (v[i].when < CLOCK_VALID_EPOCH || v[i].when > now + DAY) { v[i].when = now; dated = 1; }   /* deleted without a right date */
        old += now - v[i].when > TRASH_DAYS * DAY;
    }
    time_t due = due_get(due_path);
    if (!old) { if (due) due_set(due_path, 0); }
    else if (due < CLOCK_VALID_EPOCH || due > now) due_set(due_path, now);   /* first look (or the clock went back): only noted */
    else if (now - due >= DAY) {
        for (int i = 0; i < n; ++i)   /* only what was too old at the first look as well */
            if (due - v[i].when <= TRASH_DAYS * DAY || trash_drop(card, &v[i]) != 0) v[w++] = v[i];
        dated |= w != n;
        n = w;
        due_set(due_path, 0);
    }
    if (dated) trash_save(card, v, n);
    free(v);
}

void trash_check(void) {
    if (read_only() || !clock_valid()) return;
    for (int i = 0; i < 2; ++i) check_card(trash_card(i), clock_now());
    trash_purge();
}
