/* SPDX-License-Identifier: AGPL-3.0-only */
/* "Switch game": the reel over the paused game (games_reel.h). It opens on the running game, and the order stays as it
 * was while the user switches: every game keeps its place (user decision 2026-12-27). A game started from the library
 * or Recents makes a new order, played last first. */
#include "domains/games/games_reel.h"
#include "domains/games/game_overlay_screen.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_jump.h"
#include "domains/games/games_look.h"
#include "domains/games/games_ports.h"

#define SWITCH_MAX 64

static wall_ref_t g_ref[SWITCH_MAX];
static int        g_n, g_sel, g_ask;   /* g_ask: "your spot can't be saved" is shown */

static Uint32     g_order[SWITCH_MAX];  /* the games in their places */
static int        g_on, g_own;          /* how many; the running game's place in g_ref */

static Uint32 id_of(const wall_ref_t *v) { return glook_hash(games_wall_rom(v)->path, 0); }
void games_reel_switch_fresh(void) { g_on = 0; }

static void collect(void) {
    wall_ref_t v[SWITCH_MAX], own;
    int n = games_jump_recent(v, SWITCH_MAX), known = 0;
    int all = n;
    n = 0;   /* no PortMaster games: one is a program of its own, nothing leads back from it (user decision 2026-12-29) */
    for (int i = 0; i < all; ++i) if (!games_own_program(v[i].con)) v[n++] = v[i];
    g_n = g_own = 0;
    if (!game_overlay_ref(&own)) return;
    Uint32 me = id_of(&own), id[SWITCH_MAX];
    for (int i = 0; i < n; ++i) id[i] = id_of(&v[i]);
    for (int k = 0; k < g_on; ++k) known |= g_order[k] == me;
    if (!known) { g_order[0] = me; g_on = 1; }
    for (int i = 0; i < n; ++i) {   /* not in it yet: at the end */
        int k = 0;
        while (k < g_on && g_order[k] != id[i]) ++k;
        if (k == g_on && g_on < SWITCH_MAX) g_order[g_on++] = id[i];
    }
    for (int k = 0; k < g_on; ++k) {
        if (g_order[k] == me) { g_own = g_n; g_ref[g_n++] = own; continue; }
        for (int i = 0; i < n; ++i) if (id[i] == g_order[k]) { g_ref[g_n++] = v[i]; break; }   /* forgotten meanwhile: left out */
    }
}

int games_reel_switch_any(void) { collect(); return g_n > 1; }

void games_reel_switch_open(int from_play) {
    collect();
    g_sel = g_own;
    g_ask = 0;
    games_reel_enter(g_sel, from_play ? REEL_STEP_BACK : REEL_STILL);
}

int games_reel_switch_action(input_action_t act) {
    int was = g_sel;
    if (act == ACT_BACK && g_ask) { g_ask = 0; return REEL_STAY; }
    if (act == ACT_BACK) return REEL_BACK;
    if (act == ACT_CONFIRM) return g_n > 0 ? REEL_PICK : REEL_BACK;
    if (act == ACT_LEFT && g_sel > 0) --g_sel;
    else if (act == ACT_RIGHT && g_sel < g_n - 1) ++g_sel;
    if (g_sel != was) g_ask = 0;
    return REEL_STAY;
}

int games_reel_switch_ref(wall_ref_t *out) { *out = g_ref[g_sel]; return g_sel != g_own; }
int games_reel_switch_sure(void) { int was = g_ask; g_ask = 1; return was; }

const char *games_reel_switch_hint(void) {
    if (g_ask) return "[A] Switch Anyway  [B] Back";
    if (g_sel == g_own) return "[A] Back to Game  [B] Back";
    return games_block(games_wall_rom(&g_ref[g_sel])) ? "[A] Why  [B] Back" : "[A] Switch  [B] Back";
}

void games_reel_switch_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (g_n > 0) games_reel_draw(ctx, r, g_ref, g_n, g_sel, g_own, games_reel_switch_hint());
}
