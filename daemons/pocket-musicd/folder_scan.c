/* SPDX-License-Identifier: AGPL-3.0-only */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "folder_scan.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

typedef struct { char *name; off_t size; time_t mtime; } fs_item_t;
static int g_sort;   /* qsort has no context argument; set per folder_scan call */

int folder_video_ext(const char *name) {
    const char *dot = name ? strrchr(name, '.') : NULL;
    if (!dot) return 0;
    return strcasecmp(dot, ".mp4") == 0 || strcasecmp(dot, ".mkv") == 0 || strcasecmp(dot, ".avi") == 0 ||
           strcasecmp(dot, ".webm") == 0 || strcasecmp(dot, ".mov") == 0;
}

int folder_name_cmp(const char *a, const char *b) {
    while (*a && *b) {
        if (isdigit((unsigned char)*a) && isdigit((unsigned char)*b)) {
            while (*a == '0') a++;
            while (*b == '0') b++;
            const char *sa = a, *sb = b;
            while (isdigit((unsigned char)*a)) a++;
            while (isdigit((unsigned char)*b)) b++;
            size_t la = (size_t)(a - sa), lb = (size_t)(b - sb);
            if (la != lb) return (la < lb) ? -1 : 1;
            int c = strncmp(sa, sb, la);
            if (c != 0) return c;
        } else {
            int c = tolower((unsigned char)*a) - tolower((unsigned char)*b);
            if (c != 0) return c;
            a++; b++;
        }
    }
    return *a ? 1 : (*b ? -1 : 0);
}

static int cmp_item(const void *pa, const void *pb) {
    const fs_item_t *a = (const fs_item_t *)pa, *b = (const fs_item_t *)pb;
    if (g_sort == 1 && a->mtime != b->mtime) return a->mtime < b->mtime ? 1 : -1;
    if (g_sort == 2 && a->size != b->size) return a->size < b->size ? 1 : -1;
    return folder_name_cmp(a->name, b->name);
}

int folder_scan(const char *dir, const char *pick, int sort, int show_hidden,
                int (*accept)(const char *name), char (*out)[FOLDER_NAME_MAX], int max, int *pick_idx) {
    if (pick_idx) *pick_idx = -1;
    DIR *d = opendir(dir);
    if (!d) return -1;
    fs_item_t *items = NULL;
    int n = 0, cap = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && n < FOLDER_SCAN_CAP) {
        const char *nm = de->d_name;
        if (nm[0] == '.' && (!show_hidden || nm[1] == '\0' || (nm[1] == '.' && nm[2] == '\0'))) continue;
        if (strlen(nm) >= FOLDER_NAME_MAX || !accept(nm)) continue;   /* name filter first: stat only matches */
        char full[1024];
        if (snprintf(full, sizeof(full), "%s/%s", dir, nm) >= (int)sizeof(full)) continue;
        struct stat st;
        if (stat(full, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        if (n == cap) {
            int nc = cap ? cap * 2 : 64;
            fs_item_t *g = realloc(items, (size_t)nc * sizeof(*items));
            if (!g) break;
            items = g; cap = nc;
        }
        char *dup = strdup(nm);
        if (!dup) break;
        items[n].name = dup; items[n].size = st.st_size; items[n].mtime = st.st_mtime;
        n++;
    }
    closedir(d);
    g_sort = sort;
    if (n > 1) qsort(items, (size_t)n, sizeof(*items), cmp_item);
    int at = -1;
    for (int i = 0; pick && i < n; ++i) if (strcmp(items[i].name, pick) == 0) { at = i; break; }
    int start = 0;
    if (n > max) {
        start = (at >= 0) ? at - max / 2 : 0;
        if (start > n - max) start = n - max;
        if (start < 0) start = 0;
    }
    int cnt = 0;
    for (int i = start; i < n && cnt < max; ++i, ++cnt) {
        snprintf(out[cnt], FOLDER_NAME_MAX, "%s", items[i].name);
        if (i == at && pick_idx) *pick_idx = cnt;
    }
    for (int i = 0; i < n; ++i) free(items[i].name);
    free(items);
    return cnt;
}
