/* SPDX-License-Identifier: AGPL-3.0-only */
/* Game art choices (what to get, which systems), the estimate (§5.3) and start (§5.2). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/art_priv.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_library.h"
#include "core/dev_mode.h"
#include "core/kb.h"
#include "core/prefs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Seeds (compact): measured on the handheld, see docs/ux/scraper.md §5.3. */
#define SEED_COVER  58000u   /* measured: 40 GBA covers = 2.3 MB on the handheld */
#define SEED_SNAP   30000u
#define SEED_TITLE  25000u
#define SEED_MS     2100u    /* measured: 40 games in 86 s on Wi-Fi (network-bound, 0.2 s CPU each) */
#define SEED_DET_MS 150u    /* a guess: one look in the saved game list (a file read for match by file) */
#define SMALL_GAMES 150
#define SMALL_BYTES 10000000ull

static int  g_loaded, g_cover, g_scope = ART_SCOPE_MISSING;
static unsigned g_kinds = ART_K_COVER;
static char g_excl[ART_MAX_SYS][24];
static int  g_nexcl;

static void conf_path(char *out, size_t cap) {
    char d[512];
    prefs_dir(d, sizeof(d));
    snprintf(out, cap, "%s/game-art.conf", d[0] ? d : "/tmp");
}

static void load(void) {
    if (g_loaded) return;
    g_loaded = 1;
    char p[600], line[512];
    conf_path(p, sizeof(p));
    FILE *f = fopen(p, "r");
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        char *v = strchr(line, '=');
        if (!v) continue;
        *v++ = '\0';
        if (!strcmp(line, "kinds")) { unsigned k = (unsigned)atoi(v) & ART_K_ALL; if (k) g_kinds = k; }
        else if (!strcmp(line, "cover")) { int c = atoi(v); if (c >= 0 && c <= 2) g_cover = c; }
        else if (!strcmp(line, "scope")) { int s = atoi(v); if (s >= 0 && s <= 2) g_scope = s; }
        else if (!strcmp(line, "exclude"))
            for (char *t = strtok(v, ","); t && g_nexcl < ART_MAX_SYS; t = strtok(NULL, ","))
                snprintf(g_excl[g_nexcl++], sizeof(g_excl[0]), "%s", t);
    }
    fclose(f);
}

static void save(void) {
    if (dev_snapshot_active()) return;   /* snapshot runs never write */
    char p[600];
    conf_path(p, sizeof(p));
    FILE *f = fopen(p, "w");
    if (!f) return;
    fprintf(f, "kinds=%u\ncover=%d\nscope=%d\nexclude=", g_kinds, g_cover, g_scope);
    for (int i = 0; i < g_nexcl; ++i) fprintf(f, "%s%s", i ? "," : "", g_excl[i]);
    fprintf(f, "\n");
    fclose(f);
}

unsigned art_pref_kinds(void) { load(); return g_kinds; }
int      art_pref_scope(void) { load(); return g_scope; }
int      art_pref_cover(void) { load(); return g_cover; }
void     art_pref_set(unsigned kinds, int scope) {
    load();
    g_kinds = kinds & ART_K_ALL;
    g_scope = scope;
    save();
}
void     art_pref_set_cover(int kind) {
    load();
    g_cover = kind;
    save();
    games_cover_flush();
}

int art_included(const char *folder) {
    load();
    for (int i = 0; i < g_nexcl; ++i) if (!strcmp(g_excl[i], folder)) return 0;
    return 1;
}

void art_set_included(const char *folder, int on) {
    load();
    int at = -1;
    for (int i = 0; i < g_nexcl; ++i) if (!strcmp(g_excl[i], folder)) at = i;
    if (on && at >= 0) { memmove(&g_excl[at], &g_excl[at + 1], (size_t)(g_nexcl - at - 1) * sizeof(g_excl[0])); --g_nexcl; }
    else if (!on && at < 0 && g_nexcl < ART_MAX_SYS) snprintf(g_excl[g_nexcl++], sizeof(g_excl[0]), "%s", folder);
    save();
}

int art_sys_con(const char *folder) { return games_sys_find(folder); }

void art_sys_name(const char *folder, char *out, size_t cap) {
    int c = games_sys_find(folder);
    if (c >= 0) snprintf(out, cap, "%s", games_lib_console(c)->full_name);
    else snprintf(out, cap, "%s", folder);
}

art_est_t art_estimate(const char *folder, int scope, unsigned kinds) {
    const art_summary_t *s = art_job_summary();
    art_est_t e = {0, 0, 0, 0};
    for (int i = 0; i < s->n; ++i) {
        const art_sys_t *y = &s->sys[i];
        if (folder ? strcmp(folder, y->folder) != 0 : !art_included(y->folder)) continue;
        int left = art_details_left(y);
        if (scope == ART_SCOPE_DETAILS_ALL) { e.details += y->games; continue; }
        if (scope != ART_SCOPE_REPLACE && art_details_wanted() && left > 0) e.details += left;
        if (scope == ART_SCOPE_DETAILS) continue;
        e.games += y->fresh;
        if (scope >= ART_SCOPE_RETRY) e.games += y->miss;
        if (scope == ART_SCOPE_REPLACE) e.games += y->with_art - y->own;
    }
    unsigned cover = s->mean_bytes ? s->mean_bytes : SEED_COVER;
    unsigned per = ((kinds & ART_K_COVER) ? cover : 0) + ((kinds & ART_K_SNAP) ? SEED_SNAP * cover / SEED_COVER : 0) +
                   ((kinds & ART_K_TITLE) ? SEED_TITLE * cover / SEED_COVER : 0);
    e.bytes = (unsigned long long)e.games * per;
    unsigned ms = s->rate_ms ? s->rate_ms : SEED_MS;
    e.secs = (int)(((unsigned long long)e.games * ms + (unsigned long long)e.details * SEED_DET_MS) / 1000u);
    return e;
}

void art_time_words(int secs, char *out, size_t cap) {
    int m = (secs + 30) / 60;
    if (secs < 60) snprintf(out, cap, "under a minute");
    else if (m < 10) snprintf(out, cap, "about %d min", m);
    else if (m < 60) snprintf(out, cap, "about %d min", (m + 2) / 5 * 5);
    else {
        int half = (m + 15) / 30;   /* hours rounded to the half */
        if (half <= 2) snprintf(out, cap, "about 1 hour");
        else if (half % 2) snprintf(out, cap, "about %d.5 hours", half / 2);
        else snprintf(out, cap, "about %d hours", half / 2);
    }
}

void art_make_plan(art_plan_t *p, const char *folder, int scope) {
    memset(p, 0, sizeof(*p));
    p->kinds = art_pref_kinds();
    p->names = art_conf()->details != 0;
    p->scope = scope;
    p->with_details = art_details_wanted();
    if (folder) { p->systems[p->nsystems++] = folder; }
    else {
        load();
        for (int i = 0; i < g_nexcl && p->nexclude < ART_MAX_SYS; ++i) p->exclude[p->nexclude++] = g_excl[i];
    }
    p->est_bytes = art_estimate(folder, scope, p->kinds).bytes;
}

int art_begin(app_ctx_t *ctx, const char *folder, int scope) {
    if (scope >= ART_SCOPE_DETAILS && !art_details_wanted()) {
        shell_toast(ctx, "Turn on a detail first: year, genre or players", 0);
        return -1;
    }
    art_plan_t p;
    char err[128];
    art_make_plan(&p, folder, scope);
    if (art_job_start(&p, err, sizeof(err)) == 0) return 0;
    shell_toast(ctx, err, 1);
    return -1;
}

void art_sync_roots(void) {
    games_lib_ensure();
    const char *roots[8];
    int n = 0;
    for (int i = 0; i < 8 && games_lib_root(i); ++i) roots[n++] = games_lib_root(i);
    art_conf();   /* sets POCKET_SCRAPER_CONF before the first spawn */
    if (n) art_job_set_roots(roots, n);
}

/* The fix sheet for one library game (from the wall): its results row is read
 * once (short file read, a key press). */
void art_game_from_rom(int con, int idx, art_game_t *g) {
    memset(g, 0, sizeof(*g));
    int cnt = 0;
    const game_rom_t *roms = games_lib_roms(con, &cnt);
    if (idx < 0 || idx >= cnt) return;
    const game_rom_t *rom = &roms[idx];
    const char *folder = games_lib_console(con)->folder;
    snprintf(g->folder, sizeof(g->folder), "%s", folder);
    const char *root = games_lib_root(rom->root), *p = rom->path;
    if (root && !strncmp(p, root, strlen(root))) p += strlen(root);
    while (*p == '/') ++p;
    const char *sl = strchr(p, '/');
    snprintf(g->rel, sizeof(g->rel), "%s", sl ? sl + 1 : p);
    const char *b = strrchr(g->rel, '/');
    snprintf(g->stem, sizeof(g->stem), "%.159s", b ? b + 1 : g->rel);
    char *dot = strrchr(g->stem, '.');
    if (dot && dot != g->stem) *dot = '\0';
    snprintf(g->title, sizeof(g->title), "%s", rom->title);
    if (rom->image) snprintf(g->image, sizeof(g->image), "%s", rom->image);
    const art_summary_t *s = art_job_summary();
    for (int i = 0; i < s->n; ++i) if (!strcmp(s->sys[i].folder, folder)) g->has_list = 1;
    char path[1024], line[1024];
    snprintf(path, sizeof(path), "%s/../ES-DE/downloaded_media/%s/.pocket-scraper/results.tsv", root ? root : ".", folder);
    FILE *f = fopen(path, "r");
    size_t rl = strlen(g->rel);
    while (f && fgets(line, sizeof(line), f)) {
        if (strncmp(line, g->rel, rl) || line[rl] != '\t') continue;
        line[strcspn(line, "\r\n")] = '\0';
        char *fl[9];
        if (art_split(line, fl, 9) < 9) continue;
        static const char *k[] = {"new", "found", "check", "miss", "manual", "own", "error"};
        for (int i = 0; i < 7; ++i) if (!strcmp(fl[1], k[i])) g->state = i;
        g->flags = (strstr(fl[3], "skip") ? ARF_SKIP : 0) | (strstr(fl[3], "pending") ? ARF_PENDING : 0) |
                   (strstr(fl[3], "region") ? ARF_REGION : 0) | (strstr(fl[3], "name_user") ? ARF_NAME_USER : 0);
        snprintf(g->art, sizeof(g->art), "%s", strcmp(fl[5], "-") ? fl[5] : "");
    }
    if (f) fclose(f);
    if (g->state == AST_NEW && rom->image) g->state = AST_OWN;
    if (g->flags & ARF_PENDING) {   /* held-back art: show it */
        char stem[400];
        snprintf(stem, sizeof(stem), "%s", g->rel);
        char *d = strrchr(stem, '.');
        if (d) *d = '\0';
        snprintf(g->image, sizeof(g->image), "%s/../ES-DE/downloaded_media/%s/.pocket-scraper/pending/covers/%s.jpg", root ? root : ".", folder, stem);
    }
}
