/* SPDX-License-Identifier: AGPL-3.0-only */
/* pocket-scraper protocol 2 lines -> job status and the per-system summary
 * (docs/ux/scraper.md §12.2), plus number formatting for the game art screens. */
#define _POSIX_C_SOURCE 200809L
#include "core/art_priv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static art_summary_t g_stage;    /* filled by a status run, committed when it ends */

int art_card_path(char *out, size_t cap, const char *file) {
    const char *r = art_job_root(0);
    if (!r) { if (cap) out[0] = '\0'; return -1; }
    snprintf(out, cap, "%s/../ES-DE/.pocket-scraper/%s", r, file);
    return 0;
}

static void copy(char *dst, size_t cap, const char *src) { snprintf(dst, cap, "%s", src ? src : ""); }

/* Per-system tally of the running job (found or added). */
static art_run_sys_t *run_sys(const char *folder) {
    art_status_t *st = &g_art_st;
    for (int i = 0; i < st->nrun; ++i) if (!strcmp(st->run[i].folder, folder)) return &st->run[i];
    if (st->nrun >= ART_MAX_SYS) return NULL;
    art_run_sys_t *y = &st->run[st->nrun++];
    memset(y, 0, sizeof(*y));
    copy(y->folder, sizeof(y->folder), folder);
    return y;
}

void art_parse_job_line(char *line) {
    char *f[10];
    int n = art_split(line, f, 10);
    art_status_t *st = &g_art_st;
    if (!strcmp(f[0], "start") && n >= 2) {
        st->total = atoi(f[1]);
        if (st->state == ART_STARTING) st->state = ART_RUNNING;
        st->planned = 0;
    } else if (!strcmp(f[0], "plan") && n >= 4) {   /* every system of the job, before the first game; one on two cards comes twice */
        if (!st->planned) for (int i = 0; i < st->nrun; ++i) st->run[i].todo = st->run[i].done = 0;   /* it goes on: the counts found so far stay */
        st->planned = 1;
        art_run_sys_t *y = run_sys(f[1]);
        if (y) { y->done += atoi(f[3]); y->todo += atoi(f[2]) + atoi(f[3]); }
    } else if (!strcmp(f[0], "system") && n >= 4) {
        copy(st->system, sizeof(st->system), f[1]);
        art_run_sys_t *y = st->planned ? NULL : run_sys(f[1]);
        if (y) { memset(&y->todo, 0, sizeof(*y) - sizeof(y->folder)); y->todo = atoi(f[2]); }
    } else if (!strcmp(f[0], "progress") && n >= 5) {
        st->done = atoi(f[1]);
        st->total = atoi(f[2]);
        copy(st->system, sizeof(st->system), f[3]);
        copy(st->name, sizeof(st->name), f[4]);
    } else if (!strcmp(f[0], "result") && n >= 2) {
        /* which tally of the job / of its system a state word counts in */
        static const struct { const char *word; int at, found; } k[] = {
            {"found", 0, 1}, {"manual", 0, 1}, {"check", 1, 0}, {"miss", 2, 0}, {"error", 3, 0}, {"info", 4, 0}, {"noinfo", 5, 0}};
        art_run_sys_t *y = n >= 5 ? run_sys(f[4]) : NULL;
        int *job[] = {&st->found, &st->check, &st->miss, &st->err, &st->info, &st->noinfo};
        for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); ++i) {
            if (strcmp(f[1], k[i].word)) continue;
            ++*job[k[i].at];
            art_job_note_result(k[i].found);
            if (k[i].found && n >= 6) { copy(st->last_folder, sizeof(st->last_folder), f[4]); copy(st->last_rel, sizeof(st->last_rel), f[5]); }
            if (n >= 6) {
                static const art_game_res_t res[] = {ART_G_FOUND, ART_G_CHECK, ART_G_MISS, ART_G_MISS, ART_G_INFO, ART_G_NOINFO};
                art_log_t *g = &st->log[st->nlog++ % ART_LOG];
                g->res = res[k[i].at];
                copy(g->folder, sizeof(g->folder), f[4]);
                copy(g->rel, sizeof(g->rel), f[5]);
            }
            if (y) { int *sys[] = {&y->found, &y->check, &y->miss, &y->err, &y->info, &y->noinfo}; ++*sys[k[i].at]; ++y->done; }
        }
    } else if (!strcmp(f[0], "done") && n >= 7) {   /* details totals of the whole job, resumes included */
        if (atoi(f[5]) > st->info) st->info = atoi(f[5]);
        if (atoi(f[6]) > st->noinfo) st->noinfo = atoi(f[6]);
    } else if (!strcmp(f[0], "wait") && n >= 3) {
        long long t = atoll(f[2]);
        if (t > 0 && (st->wait_until == 0 || t < st->wait_until)) st->wait_until = t;
    } else if (!strcmp(f[0], "fatal") && n >= 3) {
        if (atoi(f[1]) != 130) copy(st->msg, sizeof(st->msg), f[2]);
    }
}

void art_status_begin(void) {
    memset(&g_stage, 0, sizeof(g_stage));
    g_art_sum.refreshing = 1;
}

static void parse_into(art_summary_t *s, char *line) {
    char *f[16];
    int n = art_split(line, f, 16);
    if (!strcmp(f[0], "sys") && n >= 12 && s->n < ART_MAX_SYS) {
        art_sys_t *y = &s->sys[s->n++];
        copy(y->folder, sizeof(y->folder), f[1]);
        y->games = atoi(f[2]); y->with_art = atoi(f[3]); y->fresh = atoi(f[4]); y->check = atoi(f[5]);
        y->miss = atoi(f[6]); y->skip = atoi(f[7]); y->own = atoi(f[8]);
        y->bytes = strtoull(f[9], NULL, 10); y->files = atoi(f[10]); y->has_list = atoi(f[11]);
        y->with_details = n >= 14 ? atoi(f[12]) : -1;   /* an older summary did not count details */
        y->no_info = n >= 14 ? atoi(f[13]) : -1;
    } else if (!strcmp(f[0], "job") && n >= 6) {
        s->job_saved = atoi(f[1]);
        s->job_done = atoi(f[2]);
        s->job_total = atoi(f[3]);
        copy(s->job_paused_by, sizeof(s->job_paused_by), f[4]);
        s->job_same_boot = atoi(f[5]);
    } else if (!strcmp(f[0], "stat") && n >= 5) {
        s->mean_bytes = (unsigned)strtoul(f[1], NULL, 10);
        s->rate_ms = (unsigned)strtoul(f[3], NULL, 10);
        s->free_bytes = strtoull(f[4], NULL, 10);
    }
}

void art_parse_status_line(char *line) { parse_into(&g_stage, line); }

void art_status_commit(void) {
    g_stage.loaded = 1;
    g_stage.refreshing = 0;
    g_art_sum = g_stage;
}

void art_summary_load_file(void) {
    char p[600];
    if (art_card_path(p, sizeof(p), "summary.tsv") != 0) return;
    FILE *fp = fopen(p, "r");
    if (!fp) return;
    art_summary_t s;
    memset(&s, 0, sizeof(s));
    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        line[strcspn(line, "\r\n")] = '\0';
        parse_into(&s, line);
    }
    fclose(fp);
    s.loaded = 1;
    s.refreshing = g_art_sum.refreshing;
    g_art_sum = s;
}

void art_fmt_count(char *out, size_t cap, long long n) {
    char raw[32];
    snprintf(raw, sizeof(raw), "%lld", n < 0 ? -n : n);
    size_t len = strlen(raw), o = 0;
    char buf[48];
    if (n < 0) buf[o++] = '-';
    for (size_t i = 0; i < len && o + 2 < sizeof(buf); ++i) {
        buf[o++] = raw[i];
        size_t left = len - i - 1;
        if (left && left % 3 == 0) buf[o++] = ',';
    }
    buf[o] = '\0';
    snprintf(out, cap, "%s", buf);
}

void art_fmt_bytes(char *out, size_t cap, unsigned long long b) {
    double mb = (double)b / 1e6;
    if (mb >= 1000.0) snprintf(out, cap, "%.1f GB", mb / 1000.0);
    else if (mb >= 10.0 || mb == 0.0) snprintf(out, cap, "%.0f MB", mb);
    else snprintf(out, cap, "%.1f MB", mb);
}

void art_job_value(char *out, size_t cap) {
    if (art_job_exists()) { art_job_line(out, cap); return; }
    out[0] = '\0';
    if (!g_art_sum.loaded) return;
    long long g = 0, w = 0;
    for (int i = 0; i < g_art_sum.n; ++i) { g += g_art_sum.sys[i].games; w += g_art_sum.sys[i].with_art; }
    char a[24], b[24];
    art_fmt_count(a, sizeof(a), w);
    art_fmt_count(b, sizeof(b), g);
    snprintf(out, cap, "%s / %s", a, b);
}
