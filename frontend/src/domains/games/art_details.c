/* SPDX-License-Identifier: AGPL-3.0-only */
/* Game details (year, maker, genre, players) beside game art (docs/ux/scraper.md
 * §3.1): how many games still lack them, how many the database has nothing on,
 * what one press should get, and the words for all of it. Details are looked up
 * without touching a cover; "get the details again" replaces them for every game,
 * one system or one game. */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/art_priv.h"
#include "domains/games/games_library.h"

#include <stdio.h>
#include <string.h>

int art_details_wanted(void) { return (art_conf()->details & (ART_D_DATE | ART_D_GENRE | ART_D_PLAYERS)) != 0; }

int art_details_left(const art_sys_t *y) {
    if (y->with_details < 0 || y->no_info < 0) return -1;
    int left = y->games - y->with_details - y->no_info;
    return left > 0 ? left : 0;
}

void art_details_totals(const char *folder, int picked, int *left, int *none, int *games) {
    const art_summary_t *s = art_job_summary();
    int l = 0, n = 0, g = 0, known = s->n > 0 && art_details_wanted();
    for (int i = 0; i < s->n; ++i) {
        const art_sys_t *y = &s->sys[i];
        if (folder ? strcmp(folder, y->folder) != 0 : (picked && !art_included(y->folder))) continue;
        g += y->games;
        if (art_details_left(y) < 0) { known = 0; continue; }
        l += art_details_left(y);
        n += y->no_info;
    }
    if (left) *left = known ? l : -1;
    if (none) *none = known ? n : 0;
    if (games) *games = g;
}

/* Games without art there; fresh: never looked for, fix: looked for already, the user has to help. */
static int art_missing(const char *folder, int *fresh, int *fix) {
    const art_summary_t *s = art_job_summary();
    int m = 0;
    *fresh = *fix = 0;
    for (int i = 0; i < s->n; ++i) {
        const art_sys_t *y = &s->sys[i];
        if (folder ? strcmp(folder, y->folder) != 0 : !art_included(y->folder)) continue;
        m += y->games - y->with_art; *fresh += y->fresh; *fix += y->miss + y->check;
    }
    return m;
}

int art_auto_scope(const char *folder) {
    const art_summary_t *s = art_job_summary();
    int left = 0, fresh = 0, miss = 0;
    if (!s->loaded) return ART_SCOPE_MISSING;
    for (int i = 0; i < s->n; ++i)
        if (folder ? !strcmp(folder, s->sys[i].folder) : art_included(s->sys[i].folder)) { fresh += s->sys[i].fresh; miss += s->sys[i].miss; }
    art_details_totals(folder, 1, &left, NULL, NULL);
    if (miss > 0 && art_pref_scope() == ART_SCOPE_RETRY) return ART_SCOPE_RETRY;
    return fresh > 0 ? ART_SCOPE_MISSING : left > 0 ? ART_SCOPE_DETAILS : ART_SCOPE_RETRY;
}

void art_missing_words(const char *folder, char *out, size_t cap) {
    char a[24];
    int left = 0, fresh, fix, m = art_missing(folder, &fresh, &fix);   /* the words of the Covers app (covers_model.c, sys_row()) */
    if (folder && !art_included(folder)) { snprintf(out, cap, "Left out"); return; }
    art_details_totals(folder, 1, &left, NULL, NULL);
    int to_fix = fresh <= 0 && fix > 0;
    art_fmt_count(a, sizeof(a), to_fix ? fix : m > 0 ? m : left);
    if (to_fix) snprintf(out, cap, "%s to fix", a);
    else if (m > 0) snprintf(out, cap, "%s missing", a);
    else if (left > 0) snprintf(out, cap, "%s without details", a);
    else snprintf(out, cap, "%s", art_job_summary()->loaded ? "Nothing missing" : "");
}
