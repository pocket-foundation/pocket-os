/* SPDX-License-Identifier: AGPL-3.0-only */
#define _GNU_SOURCE
#include "music_playlists.h"
#include "music_lists.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

static playlist_t g_pl[PL_MAX_LISTS];
static int        g_npl;
static char       g_music[600];   /* normalised music folder ("" = none) */
static char       g_dir[640];     /* <music>/playlists */
static pl_lib_t   g_lib;

static void free_list(playlist_t *pl) {
    for (int i = 0; i < pl->n; ++i) { free(pl->it[i].path); free(pl->it[i].info); }
    free(pl->it);
    pl->it = NULL;
    pl->n = 0;
}

static int has_m3u_ext(const char *name) {
    const char *dot = strrchr(name, '.');
    return dot && (strcasecmp(dot, ".m3u") == 0 || strcasecmp(dot, ".m3u8") == 0);
}

static int cmp_pl(const void *a, const void *b) {
    return strcasecmp(((const playlist_t *)a)->name, ((const playlist_t *)b)->name);
}

static int push_item(playlist_t *pl, int *cap, const char *path, const char *info, int secs) {
    if (pl->n >= PL_MAX_ITEMS) return -1;
    if (pl->n == *cap) {
        int nc = *cap ? *cap * 2 : 32;
        pl_item_t *n = realloc(pl->it, (size_t)nc * sizeof(pl_item_t));
        if (!n) return -1;
        pl->it = n;
        *cap = nc;
    }
    pl_item_t *it = &pl->it[pl->n];
    it->path = strdup(path);
    it->info = (info && info[0]) ? strdup(info) : NULL;
    it->secs = secs;
    it->lib = (g_lib.find && it->path) ? g_lib.find(it->path) : -1;
    if (!it->path) { free(it->info); return -1; }
    pl->n++;
    return 0;
}

static void load_m3u(const char *fname) {
    char full[1000], line[1100], cand[1800], info[300] = "";
    int secs = -1, cap = 0;
    snprintf(full, sizeof(full), "%.640s/%.255s", g_dir, fname);
    FILE *fp = fopen(full, "r");
    if (!fp) return;
    playlist_t *pl = &g_pl[g_npl];
    memset(pl, 0, sizeof(*pl));
    snprintf(pl->file, sizeof(pl->file), "%.255s", fname);
    snprintf(pl->name, sizeof(pl->name), "%.127s", fname);
    char *dot = strrchr(pl->name, '.');
    if (dot && dot != pl->name) *dot = '\0';
    for (char *c = pl->name; *c; ++c) if (*c == '|' || *c == '\t' || *c == '\n') *c = '-';
    while (fgets(line, sizeof(line), fp)) {
        char *s = line;
        if ((unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) s += 3;   /* BOM */
        s[strcspn(s, "\r\n")] = '\0';
        while (*s == ' ' || *s == '\t') s++;
        if (!s[0]) continue;
        if (strncmp(s, "#EXTINF:", 8) == 0) {
            secs = atoi(s + 8);
            const char *comma = strchr(s + 8, ',');
            snprintf(info, sizeof(info), "%.299s", comma ? comma + 1 : "");
            continue;
        }
        if (s[0] == '#') continue;
        if (strstr(s, "://")) snprintf(cand, sizeof(cand), "%.1000s", s);   /* a URL: kept as written */
        else {
            if (s[0] == '/') snprintf(cand, sizeof(cand), "%.1000s", s);
            else snprintf(cand, sizeof(cand), "%.640s/%.1000s", g_dir, s);
            lists_path_norm(cand);
        }
        if (push_item(pl, &cap, cand, info, secs) != 0) { pl->more = 1; break; }
        info[0] = '\0';
        secs = -1;
    }
    fclose(fp);
    g_npl++;
}

static void rescan(void) {
    for (int i = 0; i < g_npl; ++i) free_list(&g_pl[i]);
    g_npl = 0;
    if (!g_dir[0]) return;
    DIR *d = opendir(g_dir);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && g_npl < PL_MAX_LISTS)
        if (ent->d_name[0] != '.' && has_m3u_ext(ent->d_name)) load_m3u(ent->d_name);
    closedir(d);
    if (g_npl > 1) qsort(g_pl, (size_t)g_npl, sizeof(playlist_t), cmp_pl);
}

void pl_scan(const char *music_dir, const pl_lib_t *lib) {
    if (lib) g_lib = *lib;
    g_music[0] = g_dir[0] = '\0';
    if (music_dir && music_dir[0]) {
        snprintf(g_music, sizeof(g_music), "%.590s", music_dir);
        lists_path_norm(g_music);
        size_t l = strlen(g_music);
        if (l > 1 && g_music[l - 1] == '/') g_music[l - 1] = '\0';
        snprintf(g_dir, sizeof(g_dir), "%s/playlists", strcmp(g_music, "/") ? g_music : "");
    }
    rescan();
}

int pl_count(void) { return g_npl; }
const playlist_t *pl_get(int i) { return (i >= 0 && i < g_npl) ? &g_pl[i] : NULL; }

int pl_find(const char *name) {
    for (int i = 0; name && i < g_npl; ++i) if (strcasecmp(g_pl[i].name, name) == 0) return i;
    return -1;
}

/* What exFAT (and a computer reading the card) accepts, 1..40 characters,
 * valid UTF-8; never a path. */
int pl_name_ok(const char *n) {
    size_t len = n ? strlen(n) : 0;
    if (len == 0 || len > 160 || n[0] == ' ' || n[0] == '.' || n[len - 1] == ' ' || n[len - 1] == '.') return 0;
    int chars = 0;
    for (const unsigned char *p = (const unsigned char *)n; *p; ++chars) {
        if (*p < 0x20 || *p == 0x7F || strchr("\"*/:<>?\\|", *p)) return 0;
        int k = *p < 0x80 ? 0 : (*p >> 5) == 6 ? 1 : (*p >> 4) == 14 ? 2 : (*p >> 3) == 30 ? 3 : -1;
        if (k < 0) return 0;
        for (++p; k > 0; --k, ++p) if ((*p & 0xC0) != 0x80) return 0;
    }
    return chars <= PL_NAME_MAX;
}

/* A path as it is written in the file: relative to the playlists folder when
 * it is inside the music folder, else absolute. */
static void rel_path(const char *abs, char *out, size_t cap) {
    size_t ld = strlen(g_dir), lm = strlen(g_music);
    if (ld && strncmp(abs, g_dir, ld) == 0 && abs[ld] == '/') snprintf(out, cap, "%s", abs + ld + 1);
    else if (lm > 1 && strncmp(abs, g_music, lm) == 0 && abs[lm] == '/') snprintf(out, cap, "../%s", abs + lm + 1);
    else snprintf(out, cap, "%s", abs);
}

static int write_list(const char *file, const pl_item_t *it, int n) {
    char path[1000], tmp[1010], rel[1100], info[300];
    if (mkdir(g_dir, 0777) != 0 && errno != EEXIST) return PL_ERR_IO;
    snprintf(path, sizeof(path), "%.640s/%.255s", g_dir, file);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *fp = fopen(tmp, "w");
    if (!fp) return PL_ERR_IO;
    fprintf(fp, "#EXTM3U\n");
    for (int i = 0; i < n; ++i) {
        int secs = it[i].secs;
        const char *inf = it[i].info;
        if (it[i].lib >= 0 && g_lib.describe) { info[0] = '\0'; g_lib.describe(it[i].lib, info, sizeof(info), &secs); inf = info; }
        if (inf || secs >= 0) fprintf(fp, "#EXTINF:%d,%s\n", secs, inf ? inf : "");
        rel_path(it[i].path, rel, sizeof(rel));
        fprintf(fp, "%s\n", rel);
    }
    int bad = ferror(fp);
    if (fclose(fp) != 0 || bad || rename(tmp, path) != 0) { remove(tmp); return PL_ERR_IO; }
    return PL_OK;
}

/* Append paths to a list being built (the copy is written, then rescanned). */
static int append(playlist_t *pl, int *cap, const char *const *paths, int n, int *added) {
    int k = 0;
    for (; k < n; ++k) {
        char p[1100];
        snprintf(p, sizeof(p), "%.1090s", paths[k]);
        lists_path_norm(p);
        if (push_item(pl, cap, p, NULL, -1) != 0) break;
    }
    if (added) *added = k;
    return k < n ? PL_ERR_FULL : PL_OK;
}

static int finish(const playlist_t *pl, int rc_add) {
    int rc = write_list(pl->file, pl->it, pl->n);
    rescan();
    return rc != PL_OK ? rc : rc_add;
}

int pl_create(const char *name, const char *const *paths, int n, int *added) {
    if (added) *added = 0;
    if (!g_dir[0] || !pl_name_ok(name)) return PL_ERR_NAME;
    if (pl_find(name) >= 0) return PL_ERR_EXISTS;
    if (g_npl >= PL_MAX_LISTS) return PL_ERR_FULL;
    playlist_t pl;
    memset(&pl, 0, sizeof(pl));
    snprintf(pl.file, sizeof(pl.file), "%.240s.m3u8", name);
    char full[1000];
    struct stat st;
    snprintf(full, sizeof(full), "%.640s/%.255s", g_dir, pl.file);
    if (stat(full, &st) == 0) return PL_ERR_EXISTS;   /* a file the scan skipped (hidden / past the cap) */
    int cap = 0, rc = append(&pl, &cap, paths, n, added);
    rc = finish(&pl, rc);
    free_list(&pl);
    return rc;
}

/* Work on a copy of playlist `name` (the scan's own list is rebuilt after). */
static int edit_begin(const char *name, playlist_t *cp, int *cap) {
    int k = pl_find(name);
    if (k < 0) return PL_ERR_NONE;
    if (g_pl[k].more) return PL_ERR_FULL;   /* an edit would drop the lines we did not load */
    memset(cp, 0, sizeof(*cp));
    snprintf(cp->file, sizeof(cp->file), "%s", g_pl[k].file);
    *cap = 0;
    for (int i = 0; i < g_pl[k].n; ++i)
        if (push_item(cp, cap, g_pl[k].it[i].path, g_pl[k].it[i].info, g_pl[k].it[i].secs) != 0) { free_list(cp); return PL_ERR_IO; }
    return PL_OK;
}

int pl_add(const char *name, const char *const *paths, int n, int *added) {
    if (added) *added = 0;
    playlist_t cp;
    int cap, rc = edit_begin(name, &cp, &cap);
    if (rc != PL_OK) return rc;
    rc = finish(&cp, append(&cp, &cap, paths, n, added));
    free_list(&cp);
    return rc;
}

int pl_remove(const char *name, int pos) {
    playlist_t cp;
    int cap, rc = edit_begin(name, &cp, &cap);
    if (rc != PL_OK) return rc;
    if (pos < 0 || pos >= cp.n) { free_list(&cp); return PL_ERR_RANGE; }
    free(cp.it[pos].path); free(cp.it[pos].info);
    memmove(cp.it + pos, cp.it + pos + 1, (size_t)(cp.n - pos - 1) * sizeof(pl_item_t));
    cp.n--;
    rc = finish(&cp, PL_OK);
    free_list(&cp);
    return rc;
}

int pl_move(const char *name, int from, int to) {
    playlist_t cp;
    int cap, rc = edit_begin(name, &cp, &cap);
    if (rc != PL_OK) return rc;
    if (from < 0 || from >= cp.n || to < 0 || to >= cp.n) { free_list(&cp); return PL_ERR_RANGE; }
    pl_item_t t = cp.it[from];
    if (from < to) memmove(cp.it + from, cp.it + from + 1, (size_t)(to - from) * sizeof(pl_item_t));
    else memmove(cp.it + to + 1, cp.it + to, (size_t)(from - to) * sizeof(pl_item_t));
    cp.it[to] = t;
    rc = from == to ? PL_OK : finish(&cp, PL_OK);
    free_list(&cp);
    return rc;
}

int pl_rename(const char *name, const char *to) {
    int k = pl_find(name), j = pl_find(to);
    if (k < 0) return PL_ERR_NONE;
    if (!pl_name_ok(to)) return PL_ERR_NAME;
    if (j >= 0 && j != k) return PL_ERR_EXISTS;   /* the same one: a case-only rename */
    const char *ext = strrchr(g_pl[k].file, '.');
    char src[1000], dst[1000];
    snprintf(src, sizeof(src), "%.640s/%.255s", g_dir, g_pl[k].file);
    snprintf(dst, sizeof(dst), "%.640s/%.240s%.10s", g_dir, to, ext ? ext : ".m3u8");
    struct stat a, b;
    if (j < 0 && stat(dst, &b) == 0 && !(stat(src, &a) == 0 && a.st_ino == b.st_ino)) return PL_ERR_EXISTS;
    if (rename(src, dst) != 0) return PL_ERR_IO;
    rescan();
    return PL_OK;
}

int pl_delete(const char *name) {
    int k = pl_find(name);
    if (k < 0) return PL_ERR_NONE;
    char path[1000];
    snprintf(path, sizeof(path), "%.640s/%.255s", g_dir, g_pl[k].file);
    if (unlink(path) != 0) return PL_ERR_IO;   /* the playlist file only: never a music file */
    rescan();
    return PL_OK;
}

const char *pl_err_word(int rc) {
    switch (rc) {
    case PL_OK:         return "ok";
    case PL_ERR_NAME:   return "name";
    case PL_ERR_EXISTS: return "exists";
    case PL_ERR_NONE:   return "none";
    case PL_ERR_FULL:   return "full";
    case PL_ERR_RANGE:  return "range";
    default:            return "io";
    }
}
