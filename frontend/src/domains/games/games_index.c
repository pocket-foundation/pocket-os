/* SPDX-License-Identifier: AGPL-3.0-only */
/* Writes the library for the web companion (games_index.h). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_index.h"
#include "domains/games/games_library.h"
#include "domains/games/games_marks.h"
#include "core/dev_mode.h"
#include "core/fsx.h"
#include "core/job1.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char path[560]; char *text; size_t n; } ijob_t;

static void run(void *job) {
    ijob_t *j = job;
    unsigned long long h = 1469598103934665603ull;
    for (size_t i = 0; i < j->n; ++i) h = (h ^ (unsigned char)j->text[i]) * 1099511628211ull;
    char head[48], was[48] = "";
    snprintf(head, sizeof(head), "v\t1\t%016llx\n", h);
    FILE *f = fopen(j->path, "r");
    if (f) { if (!fgets(was, sizeof(was), f)) was[0] = '\0'; fclose(f); }
    if (strcmp(was, head) != 0) fsx_write(j->path, head, strlen(head), j->text, j->n, 0);
}
static void drop(void *job) { free(((ijob_t *)job)->text); }
static job1_t g_w = {.name = "games-index", .stack = 128 << 10, .size = sizeof(ijob_t), .run = run, .drop = drop};

static void field(FILE *f, const char *s) {
    fputc('\t', f);
    for (; s && *s; ++s) fputc(*s == '\t' || *s == '\n' || *s == '\r' ? ' ' : *s, f);
}

void games_index_write(void) {
    ijob_t j = {.text = NULL};
    if (dev_snapshot_active() && !getenv("POCKETOS_SNAPSHOT_STATES")) return;
    if (job1_take(&g_w, &j)) drop(&j);
    if (job1_inflight(&g_w, NULL)) return;      /* the next scan has it */
    j.text = NULL;
    FILE *f = open_memstream(&j.text, &j.n);
    if (!f) return;
    for (int i = 0; games_lib_root(i); ++i) { fprintf(f, "r\t%d", i); field(f, games_lib_root(i)); fputc('\n', f); }
    for (int c = 0; c < GAMES_CON_COUNT; ++c) {
        int n = 0;
        const game_rom_t *r = games_lib_roms(c, &n);
        const game_console_t *k = games_lib_console(c);
        if (n) fprintf(f, "s\t%s\t%s\t%s\n", k->folder, k->tag, k->full_name);
        for (int i = 0; i < n; ++i) {
            const char *rel = games_lib_rel(&r[i]), *root = games_lib_root(r[i].root);
            if (!rel || strpbrk(rel, "\t\r\n") || games_is_portmaster(r[i].path)) continue;
            const char *dir = r[i].path + strlen(root) + 1;
            fprintf(f, "g\t%s\t%s\t%d\t%.*s", k->folder, rel, r[i].root, (int)(rel - 1 - dir), dir);
            field(f, r[i].title); field(f, r[i].genre);
            fprintf(f, "\t%d", r[i].year);
            field(f, r[i].maker); field(f, r[i].players);
            fprintf(f, "\t%d", r[i].favorite != 0);
            field(f, r[i].image);
            fputc('\n', f);
        }
    }
    if (fclose(f) != 0) { free(j.text); return; }
    games_marks_path("games.tsv", j.path, sizeof(j.path), 1);
    if (job1_submit(&g_w, &j) != 0) free(j.text);
}

void games_index_shutdown(void) {
    ijob_t j;
    while (job1_inflight(&g_w, NULL)) SDL_Delay(1);
    if (job1_take(&g_w, &j)) drop(&j);
    job1_stop(&g_w);
}
