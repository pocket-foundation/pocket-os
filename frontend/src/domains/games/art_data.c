/* SPDX-License-Identifier: AGPL-3.0-only */
/* The games that wait for the user (docs/ux/scraper.md §7): the results.tsv of
 * every system, read on a worker, kept where the game is still on the card and
 * its cover is unsure or not found (what did not download is simply fetched next time). Freed with the screen. */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/art_priv.h"
#include "domains/games/games_library.h"
#include "core/wake.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    int           rel, art;            /* offsets in the text arena, art -1 = none */
    unsigned char state, flags, sys, root;
    signed char   ext;                 /* its picture: -1 not looked for, 0 none, else 1 + EXT index */
    unsigned char keep;
} row_t;
typedef struct { char *p; int n, cap; } text_t;
typedef struct { row_t *v; int n, cap; } list_t;

static const char *const EXT[] = {"jpg", "png", "jpeg"};
static SDL_Thread  *g_thr;
static SDL_atomic_t g_done;
static int          g_ready = -1, g_nsys, g_nroots;
static char         g_sys[ART_MAX_SYS][24], g_roots[8][512];
static text_t       g_text;
static list_t       g_list;

static int put(text_t *t, const char *s) {
    int n = (int)strlen(s) + 1;
    if (t->n + n > t->cap) {
        int c = (t->cap ? t->cap * 2 : 16384) + n;
        char *p = realloc(t->p, (size_t)c);
        if (!p) return -1;
        t->p = p; t->cap = c;
    }
    memcpy(t->p + t->n, s, (size_t)n);
    t->n += n;
    return t->n - n;
}

static row_t *push(list_t *l, const row_t *o) {
    if (l->n == l->cap) {
        int c = l->cap ? l->cap * 2 : 256;
        row_t *v = realloc(l->v, (size_t)c * sizeof(*v));
        if (!v) return NULL;
        l->v = v; l->cap = c;
    }
    l->v[l->n] = *o;
    return &l->v[l->n++];
}

static const char *g_cmp;   /* only one worker at a time */
static int by_rel(const void *a, const void *b) {
    const row_t *x = a, *y = b;
    int c = strcmp(g_cmp + x->rel, g_cmp + y->rel);
    return c ? c : (x->rel > y->rel) - (x->rel < y->rel);   /* the newer line last */
}

static int state_of(const char *s) { return !strcmp(s, "check") ? AST_CHECK : !strcmp(s, "miss") ? AST_MISS : AST_NEW; }

static void read_one(int sys, int root) {
    char p[700], line[1024];
    text_t t = {NULL, 0, 0};
    list_t l = {NULL, 0, 0};
    snprintf(p, sizeof(p), "%s/../ES-DE/downloaded_media/%s/.pocket-scraper/results.tsv", g_roots[root], g_sys[sys]);
    FILE *f = fopen(p, "r");
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        if (!strchr(line, '\n')) continue;      /* the last line of a running job is not whole */
        line[strcspn(line, "\r\n")] = '\0';
        char *fl[9];
        if (art_split(line, fl, 9) < 9) continue;
        row_t r = {0, -1, (unsigned char)state_of(fl[1]), 0, (unsigned char)sys, (unsigned char)root, -1, 0};
        if (strstr(fl[3], "skip")) r.flags |= ARF_SKIP;
        if (strstr(fl[3], "pending")) r.flags |= ARF_PENDING;
        if ((r.rel = put(&t, fl[0])) < 0) break;
        if (r.state == AST_CHECK && strcmp(fl[5], "-") != 0) r.art = put(&t, fl[5]);
        if (!push(&l, &r)) break;
    }
    fclose(f);
    g_cmp = t.p;
    if (l.n > 1) qsort(l.v, (size_t)l.n, sizeof(row_t), by_rel);
    for (int i = 0; i < l.n; ++i) {
        row_t r = l.v[i];
        if (i + 1 < l.n && !strcmp(t.p + r.rel, t.p + l.v[i + 1].rel)) continue;   /* a newer line follows */
        if ((r.state != AST_CHECK && r.state != AST_MISS) || (r.flags & ARF_SKIP)) continue;
        int art = r.art;
        if ((r.rel = put(&g_text, t.p + r.rel)) < 0) break;
        r.art = art >= 0 ? put(&g_text, t.p + art) : -1;
        if (!push(&g_list, &r)) break;
    }
    free(t.p);
    free(l.v);
}

static int load_thread(void *u) {
    (void)u;
    for (int s = 0; s < g_nsys; ++s) for (int r = 0; r < g_nroots; ++r) read_one(s, r);
    SDL_AtomicSet(&g_done, 1);
    wake_ui();
    return 0;
}

void art_data_free(void) {
    if (g_thr) { SDL_WaitThread(g_thr, NULL); g_thr = NULL; }
    free(g_text.p);
    free(g_list.v);
    memset(&g_text, 0, sizeof(g_text));
    memset(&g_list, 0, sizeof(g_list));
    g_ready = -1;
}

static void fake_rows(void) {
    static const struct { const char *rel, *art; int state; } k[] = {
        {"Moss Kngdom (E) [b1].sfc", "Moss Kingdom (Europe)", AST_CHECK}, {"rally2_final.sfc", "Pocket Rally 2 (USA)", AST_CHECK},
        {"LANTERN.sfc", "Lantern Tower (Japan)", AST_CHECK}, {"my homebrew test.sfc", "", AST_MISS},
        {"Sky Lancers DEMO v3.sfc", "Sky Lancers (USA)", AST_CHECK}, {"unknown_0231.sfc", "", AST_MISS},
        {"Copper Cnyn.sfc", "Copper Canyon (USA)", AST_CHECK}, {"A Very Long File Name Of A Game Nobody Can Read In One Line (Proto) (1994).sfc", "", AST_MISS}};
    snprintf(g_sys[0], sizeof(g_sys[0]), "snes");
    if (!strcmp(getenv("POCKET_SCRAPER_FAKE"), "complete")) return;
    for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); ++i) {
        row_t r = {put(&g_text, k[i].rel), k[i].art[0] ? put(&g_text, k[i].art) : -1, (unsigned char)k[i].state, k[i].state == AST_CHECK ? ARF_PENDING : 0, 0, 0, -1, 1};
        push(&g_list, &r);
    }
}

void art_data_load(void) {
    art_data_free();
    const art_summary_t *s = art_job_summary();
    if (!s->loaded) return;
    g_nsys = g_nroots = 0;
    for (int i = 0; i < 8 && art_job_root(i); ++i) snprintf(g_roots[g_nroots++], sizeof(g_roots[0]), "%s", art_job_root(i));
    for (int i = 0; i < s->n; ++i)
        if (s->sys[i].games > 0 && art_included(s->sys[i].folder)) snprintf(g_sys[g_nsys++], sizeof(g_sys[0]), "%s", s->sys[i].folder);
    SDL_AtomicSet(&g_done, 0);
    g_ready = 0;
    if (art_job_fake()) { fake_rows(); SDL_AtomicSet(&g_done, 1); return; }
    g_thr = SDL_CreateThread(load_thread, "cover-list", NULL);
    if (!g_thr) load_thread(NULL);
}

void art_data_reload(void) { if (g_ready >= 0) art_data_load(); }

/* The path below the system's folder. */
static const char *rel_of(const game_rom_t *rom) {
    const char *root = games_lib_root(rom->root), *p = rom->path;
    if (root && !strncmp(p, root, strlen(root))) p += strlen(root);
    while (*p == '/') ++p;
    const char *sl = strchr(p, '/');
    return sl ? sl + 1 : p;
}

/* Marks the rows whose game is in the library (rows of one system and card are sorted by path). */
static void mark(int a, int b) {
    int n = 0, con = art_sys_con(g_sys[g_list.v[a].sys]);
    const game_rom_t *roms = con >= 0 ? games_lib_roms(con, &n) : NULL;
    for (int i = 0; i < n; ++i) {
        if (roms[i].root != g_list.v[a].root) continue;
        const char *rel = rel_of(&roms[i]);
        int lo = a, hi = b - 1;
        while (lo <= hi) {
            int m = (lo + hi) / 2, c = strcmp(g_text.p + g_list.v[m].rel, rel);
            if (c == 0) { g_list.v[m].keep = g_list.v[m].state == AST_CHECK || !roms[i].image; break; }   /* it got a cover some other way */
            if (c < 0) lo = m + 1; else hi = m - 1;
        }
    }
}

static void merge(void) {
    if (art_job_fake()) return;
    row_t *v = g_list.v;
    int n = 0;
    for (int a = 0, b; a < g_list.n; a = b) {
        for (b = a; b < g_list.n && v[b].sys == v[a].sys && v[b].root == v[a].root; ++b) {}
        mark(a, b);
    }
    row_t *o = g_list.n ? malloc((size_t)g_list.n * sizeof(row_t)) : NULL;
    for (int pass = 0; pass < 2 && o; ++pass)   /* the ones with a suggestion first */
        for (int i = 0; i < g_list.n; ++i) if (v[i].keep && (v[i].state == AST_CHECK) == !pass) o[n++] = v[i];
    free(v);
    g_list.v = o;
    g_list.n = g_list.cap = o ? n : 0;
}

int art_data_ready(void) {
    if (g_ready == 0 && SDL_AtomicGet(&g_done)) {
        if (g_thr) { SDL_WaitThread(g_thr, NULL); g_thr = NULL; }
        merge();
        g_ready = 1;
    }
    return g_ready;
}

static const row_t *at(int i) {
    static const row_t none = {0, -1, AST_NEW, 0, 0, 0, 0, 0};
    return g_ready == 1 && i >= 0 && i < g_list.n ? &g_list.v[i] : &none;
}
static const char *str(int off) { return off >= 0 && off < g_text.n ? g_text.p + off : ""; }

int         art_data_count(void) { return g_ready == 1 ? g_list.n : 0; }
int         art_data_state(int i) { return at(i)->state; }
const char *art_data_folder(int i) { return g_sys[at(i)->sys]; }
int         art_data_con(int i) { return art_sys_con(art_data_folder(i)); }
const char *art_data_guess(int i) { return str(at(i)->art); }

const char *art_data_stem(int i) {
    static char s[192];
    const char *rel = str(at(i)->rel), *b = strrchr(rel, '/');
    snprintf(s, sizeof(s), "%.191s", b ? b + 1 : rel);
    char *dot = strrchr(s, '.');
    if (dot && dot != s) *dot = '\0';
    return s;
}

/* The suggested picture, "" when there is none; the card is asked once per row. */
const char *art_data_image(int i) {
    static char p[1100];
    p[0] = '\0';
    if (g_ready != 1 || i < 0 || i >= g_list.n) return p;
    row_t *r = &g_list.v[i];
    if (!r->ext || !(r->flags & ARF_PENDING) || r->root >= g_nroots) return p;
    char stem[400];
    snprintf(stem, sizeof(stem), "%s", str(r->rel));
    char *dot = strrchr(stem, '.');
    if (dot && !strchr(dot, '/')) *dot = '\0';
    for (int k = 0; k < 3; ++k) {
        if (r->ext > 0 && r->ext != k + 1) continue;
        snprintf(p, sizeof(p), "%s/../ES-DE/downloaded_media/%s/.pocket-scraper/pending/covers/%s.%s", g_roots[r->root], g_sys[r->sys], stem, EXT[k]);
        if (r->ext > 0) return p;
        if (access(p, R_OK) == 0) { r->ext = (signed char)(k + 1); return p; }
    }
    r->ext = 0;
    p[0] = '\0';
    return p;
}

void art_data_game(int i, art_game_t *g) {
    const row_t *r = at(i);
    memset(g, 0, sizeof(*g));
    snprintf(g->folder, sizeof(g->folder), "%s", art_data_folder(i));
    snprintf(g->rel, sizeof(g->rel), "%s", str(r->rel));
    snprintf(g->stem, sizeof(g->stem), "%.159s", art_data_stem(i));
    snprintf(g->title, sizeof(g->title), "%.127s", g->stem);
    snprintf(g->art, sizeof(g->art), "%.159s", str(r->art));
    snprintf(g->image, sizeof(g->image), "%.511s", art_data_image(i));
    g->state = r->state;
    g->flags = r->flags;
    g->has_list = 1;
}

void art_data_drop(const char *folder, const char *rel) {
    for (int i = 0; g_ready == 1 && i < g_list.n; ++i) {
        if (strcmp(str(g_list.v[i].rel), rel) != 0 || strcmp(g_sys[g_list.v[i].sys], folder) != 0) continue;
        memmove(&g_list.v[i], &g_list.v[i + 1], (size_t)(g_list.n - i - 1) * sizeof(row_t));
        --g_list.n;
        return;
    }
}
