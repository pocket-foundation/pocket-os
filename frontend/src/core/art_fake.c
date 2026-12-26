/* SPDX-License-Identifier: AGPL-3.0-only */
/* POCKET_SCRAPER_FAKE (snapshot mode only): fixed game art states for
 * scripts/snapshot-ui.sh. No process, no network, no writes.
 * idle | running | paused | empty | done | wifi | play | one (one system) | reboot | limit (art list limit wait) | error,
 * and for details: complete (nothing left, some games the database has nothing
 * on) | artdone (all art, details missing) | old (a summary without detail
 * counts) | details | details-paused | details-done | refresh-done | mixed-done. */
#define _POSIX_C_SOURCE 200809L
#include "core/art_priv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *mode(void) {
    const char *f = getenv("POCKET_SCRAPER_FAKE");
    return f ? f : "";
}

static void sys(const char *folder, int games, int with_art, int fresh, int check, int miss, unsigned long long mb,
                int with_details, int no_info) {
    art_summary_t *s = &g_art_sum;
    if (s->n >= ART_MAX_SYS) return;
    art_sys_t *y = &s->sys[s->n++];
    memset(y, 0, sizeof(*y));
    snprintf(y->folder, sizeof(y->folder), "%s", folder);
    y->games = games; y->with_art = with_art; y->fresh = fresh; y->check = check; y->miss = miss;
    y->bytes = mb * 1000000ull; y->files = with_art; y->has_list = 1;
    y->with_details = with_details; y->no_info = no_info;
}

void art_fake_init(void) {
    const char *m = mode();
    memset(&g_art_sum, 0, sizeof(g_art_sum));
    g_art_sum.loaded = 1;
    g_art_sum.free_bytes = 21000000000ull;
    int full = !strcmp(m, "complete") || !strcmp(m, "artdone"), det = !strcmp(m, "complete") || strstr(m, "-done") != NULL;
    if (!strcmp(m, "old")) det = -1;
    if (full) {   /* megadrive stands for a system the database has nothing on */
        sys("gba", 412, 412, 0, 0, 0, 20, det ? 398 : 120, det ? 14 : 0);
        sys("snes", 538, 538, 0, 0, 0, 24, det ? 538 : 301, 0);
        sys("megadrive", 166, 166, 0, 0, 0, 8, 0, det ? 166 : 0);
    } else if (strcmp(m, "empty") != 0) {
        sys("gba", 412, 380, 0, 4, 28, 18, det < 0 ? -1 : det ? 398 : 120, det < 0 ? -1 : det ? 14 : 0);
        sys("snes", 538, 538, 0, 0, 0, 24, det < 0 ? -1 : det ? 538 : 301, det < 0 ? -1 : 0);
        sys("arcade", 902, 0, 902, 0, 0, 0, det < 0 ? -1 : 0, det < 0 ? -1 : det ? 902 : 0);
        sys("psx", 61, 57, 0, 0, 4, 3, det < 0 ? -1 : det ? 61 : 12, det < 0 ? -1 : 0);
        sys("gbc", 233, 222, 0, 27, 11, 12, det < 0 ? -1 : det ? 201 : 0, det < 0 ? -1 : det ? 32 : 0);
        sys("megadrive", 166, 166, 0, 0, 0, 8, det < 0 ? -1 : 0, det < 0 ? -1 : det ? 166 : 0);
    }
    unsigned gen_a = g_art_st.art_gen, gen_f = g_art_st.fin_gen;
    memset(&g_art_st, 0, sizeof(g_art_st));
    g_art_st.art_gen = gen_a;
    g_art_st.fin_gen = gen_f;
    g_art_st.eta_s = -1;
    static const art_run_sys_t run[] = {{"gba", 32, 32, 28, 4, 0, 0, 0, 0}, {"snes", 60, 21, 19, 0, 2, 0, 0, 0}, {"arcade", 902, 0, 0, 0, 0, 0, 0, 0}, {"psx", 4, 0, 0, 0, 0, 0, 0, 0},
        {"gbc", 38, 0, 0, 0, 0, 0, 0, 0}, {"megadrive", 0, 0, 0, 0, 0, 0, 0, 0}, {"gb", 88, 0, 0, 0, 0, 0, 0, 0}};
    if (!strcmp(m, "done")) {
        g_art_st.state = ART_DONE;
        memcpy(g_art_st.run, run, sizeof(run));
        for (int i = 1; i < 5; ++i) { art_run_sys_t *y = &g_art_st.run[i]; y->done = y->todo; y->miss = y->todo / 9; y->found = y->todo - y->miss; }
        g_art_st.nrun = 5;
        g_art_st.found = 441; g_art_st.miss = 31; g_art_st.check = 12; g_art_st.err = 3;
    } else if (!strcmp(m, "error")) {
        g_art_st.state = ART_ERROR;
        g_art_st.done = 120; g_art_st.total = 949;
        snprintf(g_art_st.msg, sizeof(g_art_st.msg), "the art server is busy. try again later");
    }
    static const art_run_sys_t drun[] = {{"gba", 292, 292, 0, 0, 0, 0, 278, 14}, {"snes", 237, 120, 0, 0, 0, 0, 120, 0}, {"psx", 49, 0, 0, 0, 0, 0, 0, 0}};
    int d_run = !strcmp(m, "details"), d_pause = !strcmp(m, "details-paused");
    if (!strcmp(m, "details-done") || !strcmp(m, "refresh-done")) {
        g_art_st.state = ART_DONE;
        g_art_st.scope = !strcmp(m, "refresh-done") ? ART_SCOPE_DETAILS_ALL : ART_SCOPE_DETAILS;
        g_art_st.info = 1180; g_art_st.noinfo = 212;
    } else if (!strcmp(m, "mixed-done")) {
        g_art_st.state = ART_DONE;
        g_art_st.found = 441; g_art_st.miss = 31; g_art_st.check = 12; g_art_st.info = 1180; g_art_st.noinfo = 212;
    } else if (d_run || d_pause) {
        g_art_st.state = d_run ? ART_RUNNING : ART_PAUSED;
        g_art_st.why = ART_WHY_USER;
        g_art_st.scope = ART_SCOPE_DETAILS;
        memcpy(g_art_st.run, drun, sizeof(drun));
        g_art_st.nrun = 3;
        g_art_st.done = 412; g_art_st.total = 1562; g_art_st.info = 398; g_art_st.noinfo = 14;
        g_art_st.eta_s = 3 * 60;
        snprintf(g_art_st.system, sizeof(g_art_st.system), "snes");
        snprintf(g_art_st.name, sizeof(g_art_st.name), "Super Metroid (Japan, USA)");
    }
    if (!strcmp(m, "running") || !strcmp(m, "paused") || !strcmp(m, "limit") || !strcmp(m, "wifi") || !strcmp(m, "play") || !strcmp(m, "one") || !strcmp(m, "reboot")) {
        g_art_st.state = !strcmp(m, "running") || !strcmp(m, "one") ? ART_RUNNING : ART_PAUSED;
        g_art_st.why = !strcmp(m, "limit") ? ART_WHY_LIST : !strcmp(m, "wifi") ? ART_WHY_WIFI : !strcmp(m, "play") ? ART_WHY_PLAY : !strcmp(m, "reboot") ? ART_WHY_REBOOT : ART_WHY_USER;
        g_art_st.wait_until = 1797030000;
        memcpy(g_art_st.run, run, sizeof(run));
        g_art_st.nrun = !strcmp(m, "one") ? 1 : !strcmp(m, "reboot") ? 0 : 7;
        if (!strcmp(m, "one")) { snprintf(g_art_st.only, sizeof(g_art_st.only), "gba"); g_art_st.run[0].todo = 96;
            for (int i = 0; i < 9; ++i) {   /* made-up games; POCKET_SCRAPER_FAKE_LAST can put a real picture beside one */
                art_log_t *g = &g_art_st.log[g_art_st.nlog++];
                g->res = i == 3 ? ART_G_MISS : i == 6 ? ART_G_CHECK : ART_G_FOUND;
                snprintf(g->folder, sizeof(g->folder), "gba");
                snprintf(g->rel, sizeof(g->rel), "Made Up %02d (USA).gba", i);
            }
        }
        const char *last = getenv("POCKET_SCRAPER_FAKE_LAST");   /* "<system>/<file>": a cover in ES-DE that landed last */
        if (last && strchr(last, '/')) {
            snprintf(g_art_st.last_folder, sizeof(g_art_st.last_folder), "%.*s", (int)(strchr(last, '/') - last), last);
            snprintf(g_art_st.last_rel, sizeof(g_art_st.last_rel), "%s", strchr(last, '/') + 1);
        }
        g_art_st.done = 412;
        g_art_st.total = 2312;
        g_art_st.found = 380;
        g_art_st.miss = 28;
        g_art_st.check = 4;
        g_art_st.eta_s = 14 * 60;
        snprintf(g_art_st.system, sizeof(g_art_st.system), "snes");
        snprintf(g_art_st.name, sizeof(g_art_st.name), "Super Metroid (Japan, USA)");
    }
}

static void add(char **buf, size_t *len, size_t *cap, const char *line) {
    size_t n = strlen(line);
    if (*len + n + 2 > *cap) {
        size_t nc = (*cap ? *cap * 2 : 4096) + n;
        char *nb = realloc(*buf, nc);
        if (!nb) return;
        *buf = nb;
        *cap = nc;
    }
    memcpy(*buf + *len, line, n);
    *len += n;
    (*buf)[(*len)++] = '\n';
    (*buf)[*len] = '\0';
}

void art_fake_cmd(int tag, const char *const *args, char **out, size_t *len, int *code) {
    size_t cap = 0;
    *len = 0;
    *code = 0;
    add(out, len, &cap, "proto\t2");
    switch (tag) {
    case ART_CMD_ONE: {   /* POCKET_SCRAPER_FAKE_ONE=noinfo: the database has nothing on the game */
        const char *one = getenv("POCKET_SCRAPER_FAKE_ONE");
        int art = 0, none = one && !strcmp(one, "noinfo");
        for (int i = 0; args[i]; ++i) if (!strcmp(args[i], "retry")) art = 1;
        add(out, len, &cap, art ? (none ? "result\tmiss\t0\t-\tgba\tx.gba\t\t0" : "result\tfound\t100\t-\tgba\tx.gba\tX\t58000")
                                : (none ? "result\tnoinfo\t0\t-\tgba\tx.gba\t\t0" : "result\tinfo\t0\t-\tgba\tx.gba\t\t0"));
        break;
    }
    case ART_CMD_SEARCH:
        add(out, len, &cap, "cand\t100\tChrono Trigger (USA)\tusa\t\t1");
        add(out, len, &cap, "cand\t100\tChrono Trigger (Japan)\tjapan\t\t0");
        add(out, len, &cap, "cand\t100\tChrono Trigger (USA) (Beta)\tusa\tbeta\t1");
        add(out, len, &cap, "cand\t100\tChrono Trigger - Jet Bike Special (Japan) (BS)\tjapan\tbs\t0");
        add(out, len, &cap, "count\t4\t4");
        break;
    case ART_CMD_PREVIEW:
        add(out, len, &cap, "fatal\t2\tnoart");
        *code = 2;
        break;
    default:
        add(out, len, &cap, "ok\tsnapshot");
        break;
    }
}
