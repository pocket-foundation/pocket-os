/* SPDX-License-Identifier: AGPL-3.0-only */
#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "domains/search/search_discs.h"
#include "core/prefs.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

static void add_ref(const char *abs_path, void *ud) { disc_set_add(ud, abs_path); }

/* "Game.ccd" -> "Game.img" */
static void add_swap(disc_set_t *out, const char *full, const char *ext) {
    char p[1100];
    const char *dot = strrchr(full, '.');
    if (dot && snprintf(p, sizeof(p), "%.*s%s", (int)(dot - full), full, ext) < (int)sizeof(p)) disc_set_add(out, p);
}

static void scan(const char *dir, int depth, int max_depth, disc_set_t *out) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        const char *nm = de->d_name, *dot = strrchr(nm, '.');
        if (!strcmp(nm, ".") || !strcmp(nm, "..")) continue;
        char full[1024];
        struct stat st;
        if (snprintf(full, sizeof(full), "%s/%s", dir, nm) >= (int)sizeof(full) || stat(full, &st) != 0) continue;
        if (prefs_hide_entry(dir, nm, S_ISDIR(st.st_mode))) continue;
        if (S_ISDIR(st.st_mode)) { if (depth < max_depth) scan(full, depth + 1, max_depth, out); continue; }
        if (!dot || dot == nm) continue;
        if (!strcasecmp(dot, ".m3u"))      disc_m3u_each(full, add_ref, out);
        else if (!strcasecmp(dot, ".cue")) disc_cue_each(full, add_ref, out);
        else if (!strcasecmp(dot, ".ccd")) add_swap(out, full, ".img");
        else if (!strcasecmp(dot, ".mds")) add_swap(out, full, ".mdf");
    }
    closedir(d);
}

void si_disc_refs(const char *sysdir, int max_depth, disc_set_t *out) { scan(sysdir, 0, max_depth, out); }
