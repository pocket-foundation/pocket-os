/* SPDX-License-Identifier: AGPL-3.0-only */
/* "What to play": the cards in hand and what every button does (games_suggest.h). */
#include "domains/games/games_suggest_priv.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/ui.h"
#include "domains/games/game_overlay_screen.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_genre.h"
#include "domains/games/games_hero.h"
#include "domains/games/games_saves.h"
#include "domains/games/games_time.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { pick_t *v; int n, i; } hand_t;
static hand_t   H[GAMES_CON_COUNT + 1];   /* the last one: all systems */
static int      g_con = -1;
static unsigned g_gen, g_rev;             /* library and play time the hands were made from */
static unsigned g_seed;
static time_t   g_spot;                   /* its saved spot when the game was started */
static Uint32   g_pressed, g_shown;
static int      g_start, g_played;        /* A was pressed: the card comes forward; its game was started */

#define NOW (&H[g_con < 0 ? GAMES_CON_COUNT : g_con])
static int none(const hand_t *h) { return h->n == 1 && h->v[0].ref.con < 0; }

static int playable(void) { for (int c = 0; c < GAMES_CON_COUNT; ++c) if (games_pick_any(c)) return 1; return 0; }

static void deal(const unsigned *late, int nl) {
    hand_t *h = NOW;
    free(h->v);
    h->i = 0;
    g_seed = g_seed * 1664525u + 1013904223u + (unsigned)SDL_GetPerformanceCounter();
    const char *e = getenv("POCKETOS_DECK_SEED");   /* tests: the same hand every time */
    h->n = games_pick_deal(g_con, e ? (unsigned)atoi(e) : g_seed, late, nl, &h->v);
    if (h->v && (h->n > 2 || h->n == 0)) {   /* room for it was left */
        h->v[h->n] = (pick_t){.ref = {-1, -1}, .key = h->n ? 2 : playable() ? 4 : 6, .why = (unsigned char)(h->n ? 0 : playable() ? 1 : 2)};
        ++h->n;
    }
    g_gen = games_lib_gen();
}

static const pick_t *top(void) { const hand_t *h = NOW; return h->n > 0 ? &h->v[h->i] : NULL; }
static void shown(void) { const pick_t *p = top(); if (p && p->ref.con >= 0) games_pick_seen(p->key); }

void games_suggest_close(void) {
    games_pick_save();
    for (int c = 0; c <= GAMES_CON_COUNT; ++c) { free(H[c].v); H[c] = (hand_t){NULL, 0, 0}; }
    g_con = -1;
    g_start = 0;
    sm_shuffle_end();
    sm_forward(0);
}

void games_suggest_open(int con) {
    games_suggest_close();
    g_con = con;
    deal(NULL, 0);
    if (!NOW->n) return;
    sm_show(NOW->v, NOW->n, 0, SM_OPEN, 0);
    shown();
}

/* The library was read again: the same cards, wherever their games are now; one that is gone goes. */
typedef struct { unsigned key; wall_ref_t ref; } where_t;
static int by_key(const void *a, const void *b) { unsigned x = ((const where_t *)a)->key, y = ((const where_t *)b)->key; return x < y ? -1 : x > y; }
static void follow(void) {
    if (g_gen == games_lib_gen()) return;
    g_gen = games_lib_gen();
    hand_t *h = NOW;
    for (int c = 0; c <= GAMES_CON_COUNT; ++c) if (&H[c] != h) { free(H[c].v); H[c] = (hand_t){NULL, 0, 0}; }
    int all = 0, k = 0, n = 0, i = 0;
    for (int c = 0; c < GAMES_CON_COUNT; ++c) all += games_lib_rom_count(c);
    where_t *w = all ? malloc((size_t)all * sizeof(*w)) : NULL;
    for (int c = 0; w && c < GAMES_CON_COUNT; ++c) {
        int m = 0;
        const game_rom_t *roms = games_lib_roms(c, &m);
        for (int j = 0; j < m; ++j) w[k++] = (where_t){games_pick_key(&roms[j]), {(short)c, (short)j}};
    }
    if (w) qsort(w, (size_t)k, sizeof(*w), by_key);
    for (int j = 0; j < h->n; ++j) {
        pick_t p = h->v[j];
        if (p.ref.con >= 0) {
            where_t q = {p.key, {0, 0}}, *f = w ? bsearch(&q, w, (size_t)k, sizeof(*w), by_key) : NULL;
            if (!f) continue;
            p.ref = f->ref;
        }
        if (j == h->i) i = n;
        h->v[n++] = p;
    }
    free(w);
    h->n = n;
    h->i = i;
    if (!n || (n == 1 && h->v[0].ref.con < 0 && !h->v[0].why)) deal(NULL, 0);
    if (h->n) sm_show(h->v, h->n, h->i, SM_STAND, 0);
}

/* Back from the game on the top card: the card says so. */
static void came_back(void) {
    hand_t *h = NOW;
    if (!g_played || !h->n || h->v[h->i].ref.con < 0) return;
    pick_t *p = &h->v[h->i];
    if (g_rev == games_time_rev() && g_spot == games_saved_at(games_wall_rom(&p->ref))) return;
    g_played = 0;
    p->spot = games_has_spot(games_wall_rom(&p->ref)) != 0;
    p->pile = p->spot ? PICK_LEFT : PICK_AGAIN;
    p->why = WHY_NOW;
    sc_forget(p->key);
}

const wall_ref_t *games_suggest_ref(void) { const pick_t *p = top(); return p && p->ref.con >= 0 ? &p->ref : NULL; }

/* ---- buttons ---- */

static void shuffle(void) {
    hand_t *h = NOW;
    unsigned late[4];
    int nl = 0;
    for (int j = h->i - 3 < 0 ? 0 : h->i - 3; j <= h->i; ++j) if (h->v[j].ref.con >= 0) late[nl++] = h->v[j].key;
    sm_gather(h->v, h->n, h->i);
    games_pick_forget();
    deal(late, nl);
    if (!sm_shuffling()) { sm_show(h->v, h->n, 0, SM_STAND, 0); shown(); }
}

static void settle(void) {   /* a button during the trick: it is over */
    if (!sm_shuffling()) return;
    sm_shuffle_end();
    sm_show(NOW->v, NOW->n, NOW->i, SM_STAND, 0);
    shown();
}

static void system_step(int d) {
    int c = g_con;
    do c = c + d < -1 ? GAMES_CON_COUNT - 1 : c + d >= GAMES_CON_COUNT ? -1 : c + d; while (c >= 0 && !games_pick_any(c));
    if (c == g_con) return;
    sm_shuffle_end();
    g_con = c;
    if (!NOW->n) deal(NULL, 0);
    if (NOW->n) sm_show(NOW->v, NOW->n, NOW->i, SM_OPEN, 0);
    shown();
}

int games_suggest_action(app_ctx_t *ctx, input_action_t act) {
    (void)ctx;
    hand_t *h = NOW;
    Uint32 now = SDL_GetTicks();
    if (g_start) return SUGGEST_STAY;
    if (act == ACT_BACK) return SUGGEST_BACK;
    if (!h->n) return SUGGEST_STAY;
    if (act == ACT_L1 || act == ACT_R1) { system_step(act == ACT_R1 ? 1 : -1); return SUGGEST_STAY; }
    int end = h->v[h->i].ref.con < 0;
    if (act == ACT_SELECT || (act == ACT_CONFIRM && end && !none(h) && !sm_shuffling())) {
        if (h->n > 3) shuffle(); else sm_show(h->v, h->n, h->i, SM_WALL, 0);
        return SUGGEST_STAY;
    }
    if (act == ACT_CONFIRM && sm_shuffling()) { settle(); return SUGGEST_STAY; }   /* never a game nobody has seen */
    if (act != ACT_RIGHT && act != ACT_CTX && act != ACT_LEFT && act != ACT_CONFIRM) return SUGGEST_STAY;
    settle();
    if (act == ACT_CONFIRM) { if (!end) { g_start = 1; sm_forward(1); } return SUGGEST_STAY; }
    int to = h->i + (act == ACT_LEFT ? -1 : 1), quick = now - g_pressed < 230;
    g_pressed = now;
    if (to < 0 || to >= h->n) { sm_show(h->v, h->n, h->i, SM_WALL, 0); return SUGGEST_STAY; }
    h->i = to;
    sm_show(h->v, h->n, to, act == ACT_LEFT ? SM_PREV : SM_NEXT, quick);
    shown();
    return SUGGEST_STAY;
}

/* ---- a frame ---- */

void games_suggest_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (!NOW->n) games_suggest_open(g_con);
    follow();
    came_back();
    hand_t *h = NOW;
    g_shown = SDL_GetTicks() | 1u;
    if (!h->n) return;
    if (ui_dots() && none(h)) { sd_none(ctx, r, h->v[0].why == 1, g_con < 0 ? "All systems" : games_wall_label(g_con)); return; }
    if (ui_dots()) draw_rect(r, 0, 0, SCREEN_W, KB_CONTENT_H, app_theme(ctx)->bg);
    sc_take();
    static const int ORDER[6] = {0, 1, 2, 3, -1, 4};   /* 4: the next one to come */
    int moving = sm_moving(), one = 0, there = 1;
    for (int k = 0; k < 6; ++k) {
        int j = h->i + ORDER[k];
        if (j < 0 || j >= h->n || sc_find(&h->v[j])) continue;
        /* drawing one takes a few ms: the top one at once, the others one a frame while nothing moves (or under the trick) */
        int got = sc_want(ctx, r, &h->v[j], !ORDER[k] || (!one && (!moving || sm_shuffling() == 1)));
        one |= got;
        if (k < 4 && !got) there = 0;
        if (!got) motion_poke();
    }
    if (sm_shuffling() == 3 || (sm_shuffling() == 2 && there)) {
        sm_shuffle_end();
        sm_show(h->v, h->n, h->i, SM_TURN, 0);
        shown();
    }
    sm_draw(ctx, r, h->v, h->n, h->i);
    if (ui_dots()) sd_page(ctx, r, &h->v[h->i], h->v[h->n - 1].ref.con < 0 ? h->n : h->n + 1, h->i, sm_shuffling() != 0, g_con < 0 ? "All systems" : games_wall_label(g_con));
    const scard_t *c = sc_find(&h->v[h->i]);
    if (c && c->aw && !sm_shuffling()) games_hero_stands(games_wall_rom(&h->v[h->i].ref)->path, sm_art(c));   /* the launch takes it from here */
}

void games_suggest_tick(app_ctx_t *ctx, int on) {
    if (g_start && on && sm_forward_done()) {
        const wall_ref_t *ref = games_suggest_ref();
        g_start = 0;
        g_played = 1;
        g_rev = games_time_rev();
        games_pick_save();
        g_spot = ref ? games_saved_at(games_wall_rom(ref)) : 0;
        if (ref) game_overlay_launch(ctx, ref, 0);
        sm_forward(0);
    }
    if (on || !g_shown || SDL_GetTicks() - g_shown < 3000) return;
    g_shown = 0;
    games_pick_save();
    sc_free();
    sm_free();
}

void games_suggest_shutdown(void) {
    games_suggest_close();
    sc_stop();
    sm_free();
    games_genre_shutdown();
}

/* ---- words ---- */

const char *games_suggest_hint(void) {
    static char h[128];
    const hand_t *n = NOW;
    const pick_t *p = top();
    if (!p || none(n)) return "[B] Back  [L1 R1] System";
    if (p->ref.con < 0) return "[A] Shuffle  [B] Back  [L1 R1] System";
    snprintf(h, sizeof(h), "[A] %s  %s[Y] Options  [B] Back  %s[L1 R1] System", games_will_continue(games_wall_rom(&p->ref)) ? "Continue" : "Play",
             n->i + 1 < n->n ? "[X] Next  " : "", n->n > 3 ? "[SELECT] Shuffle  " : "");
    return h;
}

const char *games_suggest_crumb(void) { return g_con < 0 ? "What to play" : games_wall_label(g_con); }
