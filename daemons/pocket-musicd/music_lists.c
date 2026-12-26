/* SPDX-License-Identifier: AGPL-3.0-only */
#define _GNU_SOURCE
#include "music_lists.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LIKES_MAX 20000

static char  **g_likes;      /* sorted (strcmp), owned strings */
static int     g_nlikes;

void lists_conf_path(const char *leaf, char *out, size_t cap) {
    const char *mc = getenv("POCKET_MUSIC_CONF"), *pr = getenv("POCKETOS_PREFS"), *root = getenv("POCKET_FILES_ROOT");
    char dir[480];
    if (mc && mc[0]) {
        snprintf(dir, sizeof(dir), "%.479s", mc);
        char *sl = strrchr(dir, '/');
        if (sl) *sl = '\0'; else snprintf(dir, sizeof(dir), ".");
        if (strcmp(leaf, "music.conf") == 0) { snprintf(out, cap, "%s", mc); return; }
    } else if (pr && pr[0]) {
        snprintf(dir, sizeof(dir), "%.479s", pr);
        char *sl = strrchr(dir, '/');
        if (sl) *sl = '\0'; else snprintf(dir, sizeof(dir), ".");
    } else {
        snprintf(dir, sizeof(dir), "%.460s/.pocketos", (root && root[0]) ? root : "/mnt/SD1");
    }
    snprintf(out, cap, "%s/%s", dir, leaf);
}

/* Write-then-rename so a power cut never leaves a half file. */
static FILE *open_tmp(const char *path, char *tmp, size_t cap) {
    snprintf(tmp, cap, "%s.tmp", path);
    return fopen(tmp, "w");
}

static int close_tmp(FILE *fp, const char *tmp, const char *path) {
    int bad = ferror(fp);
    if (fclose(fp) != 0 || bad) { remove(tmp); return -1; }
    return rename(tmp, path);
}

void lists_path_norm(char *p) {
    for (char *c = p; *c; ++c) if (*c == '\\') *c = '/';
    char *out = p;
    for (const char *in = p; *in;) {
        if (in[0] == '/' && in[1] == '/') { in++; continue; }
        if (in[0] == '/' && in[1] == '.' && (in[2] == '/' || in[2] == '\0')) { in += 2; continue; }
        if (in[0] == '/' && in[1] == '.' && in[2] == '.' && (in[3] == '/' || in[3] == '\0') && out > p) {
            while (out > p && out[-1] != '/') out--;   /* drop the last component */
            if (out > p) out--;
            in += 3;
            continue;
        }
        *out++ = *in++;
    }
    *out = '\0';
    if (p[0] == '\0') { p[0] = '/'; p[1] = '\0'; }
}

static int cmp_str(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

void lists_likes_load(void) {
    for (int i = 0; i < g_nlikes; ++i) free(g_likes[i]);
    free(g_likes);
    g_likes = NULL; g_nlikes = 0;
    char path[600], line[1100];
    lists_conf_path("music_likes.txt", path, sizeof(path));
    FILE *fp = fopen(path, "r");
    if (!fp) return;
    int cap = 0;
    while (fgets(line, sizeof(line), fp) && g_nlikes < LIKES_MAX) {
        line[strcspn(line, "\r\n")] = '\0';
        if (!line[0] || line[0] == '#') continue;
        if (g_nlikes == cap) {
            cap = cap ? cap * 2 : 64;
            char **n = realloc(g_likes, (size_t)cap * sizeof(char *));
            if (!n) break;
            g_likes = n;
        }
        if (!(g_likes[g_nlikes] = strdup(line))) break;
        g_nlikes++;
    }
    fclose(fp);
    if (g_nlikes > 1) qsort(g_likes, (size_t)g_nlikes, sizeof(char *), cmp_str);
}

static int like_pos(const char *path, int *found) {
    int lo = 0, hi = g_nlikes;
    while (lo < hi) {
        int mid = (lo + hi) / 2, c = strcmp(g_likes[mid], path);
        if (c == 0) { *found = 1; return mid; }
        if (c < 0) lo = mid + 1; else hi = mid;
    }
    *found = 0;
    return lo;
}

int lists_is_liked(const char *path) {
    int found = 0;
    if (path && path[0] && g_nlikes > 0) like_pos(path, &found);
    return found;
}

int lists_like_set(const char *path, int on) {
    if (!path || !path[0]) return -1;
    int found = 0, at = like_pos(path, &found);
    if (on == found) return 0;
    if (on) {
        if (g_nlikes >= LIKES_MAX) return -1;
        char **n = realloc(g_likes, (size_t)(g_nlikes + 1) * sizeof(char *));
        char *s = strdup(path);
        if (!n || !s) { free(s); if (n) g_likes = n; return -1; }
        g_likes = n;
        memmove(g_likes + at + 1, g_likes + at, (size_t)(g_nlikes - at) * sizeof(char *));
        g_likes[at] = s;
        g_nlikes++;
    } else {
        free(g_likes[at]);
        memmove(g_likes + at, g_likes + at + 1, (size_t)(g_nlikes - at - 1) * sizeof(char *));
        g_nlikes--;
    }
    char file[600], tmp[620];
    lists_conf_path("music_likes.txt", file, sizeof(file));
    FILE *fp = open_tmp(file, tmp, sizeof(tmp));
    if (!fp) return -1;
    for (int i = 0; i < g_nlikes; ++i) fprintf(fp, "%s\n", g_likes[i]);
    return close_tmp(fp, tmp, file);
}

static const char *const k_eq_keys[3] = {"eq_bass=", "eq_mid=", "eq_treble="};

void lists_conf_load(music_conf_t *c) {
    memset(c, 0, sizeof(*c));
    c->rg_mode = 1;
    c->autoplay = 1;
    char path[600], line[128];
    lists_conf_path("music.conf", path, sizeof(path));
    FILE *fp = fopen(path, "r");
    if (!fp) return;
    while (fgets(line, sizeof(line), fp)) {
        for (int b = 0; b < 3; ++b)
            if (strncmp(line, k_eq_keys[b], strlen(k_eq_keys[b])) == 0) c->eq[b] = atoi(line + strlen(k_eq_keys[b]));
        if (strncmp(line, "crossfade=", 10) == 0) c->xfade = atoi(line + 10);
        else if (strncmp(line, "replaygain=", 11) == 0) c->rg_mode = atoi(line + 11);
        else if (strncmp(line, "rg_preamp=", 10) == 0) c->rg_preamp = atoi(line + 10);
        else if (strncmp(line, "autoplay=", 9) == 0) c->autoplay = atoi(line + 9) != 0;
    }
    fclose(fp);
    if (c->xfade < 0 || c->xfade > 12) c->xfade = 0;
    if (c->rg_mode < 0 || c->rg_mode > 2) c->rg_mode = 1;
    if (c->rg_preamp < -15 || c->rg_preamp > 15) c->rg_preamp = 0;
}

int lists_conf_save(const music_conf_t *c) {
    char path[600], tmp[620];
    lists_conf_path("music.conf", path, sizeof(path));
    FILE *fp = open_tmp(path, tmp, sizeof(tmp));
    if (!fp) return -1;
    for (int b = 0; b < 3; ++b) fprintf(fp, "%s%d\n", k_eq_keys[b], c->eq[b]);
    fprintf(fp, "crossfade=%d\nreplaygain=%d\nrg_preamp=%d\nautoplay=%d\n", c->xfade, c->rg_mode, c->rg_preamp, c->autoplay);
    return close_tmp(fp, tmp, path);
}
