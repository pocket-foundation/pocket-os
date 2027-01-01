/* SPDX-License-Identifier: AGPL-3.0-only */
/* Emulation settings: tabs, cursor, buttons and what they do (saves_app.h). */
#define _DEFAULT_SOURCE   /* strdup */
#include "domains/games/saves_app.h"
#include "domains/games/saves_priv.h"
#include "core/dev_mode.h"
#include "core/kb.h"
#include "core/types.h"
#include "core/ui.h"
#include "domains/games/achv_off.h"
#include "domains/games/achv_off_tab.h"
#include "domains/games/game_overlay_screen.h"
#include "domains/games/games_bios_all.h"
#include "domains/games/games_sys_all.h"
#include "domains/games/games_prompt.h"
#include "domains/games/games_saves.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static saves_view_t V;
static int g_asked;   /* saves the running clean-up was asked to delete */
static int g_open_bios, g_open_con;   /* saves_app_open_bios(), until on_enter */

const saves_view_t *saves_view(void) { return &V; }

const save_game_t *saves_game(void) {
    const save_set_t *s = saves_set();
    return V.game >= 0 && V.game < s->n ? &s->v[V.game] : NULL;
}

static void clamp(void) {
    const save_set_t *s = saves_set();
    if (V.game >= s->n) V.game = s->n > 0 ? s->n - 1 : 0;
    const save_game_t *g = saves_game();
    if (!g) V.inside = 0;
    else if (V.save >= g->n) V.save = g->n - 1;
}

/* The list changes its order or is read again: the cursor stays on its game. */
static void follow(const char *folder, const char *stem) {
    const save_set_t *s = saves_set();
    int at = -1;
    for (int i = 0; i < s->n && at < 0; ++i)
        if (!strcmp(s->v[i].stem, stem) && !strcmp(s->v[i].folder, folder)) at = i;
    if (at >= 0) V.game = at;
    else { V.inside = 0; V.save = 0; saves_sheet_close(); }   /* its last save is gone */
    clamp();
}

static void poll(app_ctx_t *ctx) {
    const save_game_t *g = saves_game();
    char *folder = g ? strdup(g->folder) : NULL, *stem = g ? strdup(g->stem) : NULL;
    int gone, moved = saves_relink();
    long long freed;
    if (saves_poll(&gone, &freed)) {
        moved = 1;
        games_thumbs_flush();
        V.armed = 0;
        if (gone >= 0) {
            char m[80], n[24], b[24];
            saves_count(gone, n, sizeof(n));
            saves_bytes(freed, b, sizeof(b));
            if (gone < g_asked) snprintf(m, sizeof(m), "%d of %d deleted, the card refused the rest", gone, g_asked);
            else snprintf(m, sizeof(m), "%s deleted \xC2\xB7 %s freed", n, b);
            shell_toast(ctx, m, gone < g_asked);
            games_state_refresh();   /* the paused game's own list */
            games_saves_invalidate();
        }
    }
    if (moved && folder && stem) follow(folder, stem);
    else if (moved) clamp();
    free(folder);
    free(stem);
    if (dev_snapshot_active() && !saves_ready()) SDL_Delay(5);
}

/* ---- what the buttons do ---- */

static void play(app_ctx_t *ctx, const save_game_t *g) {
    if (!g->rom) { shell_toast(ctx, "This game is not on the card", 1); return; }
    if (!g->folder[0]) return;
    game_overlay_open_at(ctx, g->rom->path, g->f[V.save].slot);
}

static void remove_saves(app_ctx_t *ctx, const save_game_t *g, const int *slots, int n) {
    if (saves_busy()) { shell_toast(ctx, "One moment\xE2\x80\xA6", 0); return; }
    g_asked = n;
    if (saves_delete(g, slots, n) != 0) shell_toast(ctx, "Couldn't delete that", 1);
}

static void clean_up(app_ctx_t *ctx, const save_game_t *g, int keep) {
    int *slots = malloc((size_t)g->n * sizeof(*slots)), n = 0, q = 0;
    if (!slots) return;
    for (int i = 0; i < g->n; ++i)
        if (g->f[i].slot >= GST_QUICK && ++q > keep) slots[n++] = g->f[i].slot;
    remove_saves(ctx, g, slots, n);
    free(slots);
}

static void in_game(app_ctx_t *ctx, input_action_t act, const save_game_t *g) {
    int s = V.save, was = V.armed;
    V.armed = 0;
    if (act == ACT_BACK) { V.inside = V.save = 0; return; }
    if (act == ACT_LEFT) --s;
    else if (act == ACT_RIGHT) ++s;
    else if (act == ACT_UP) s -= SAVES_COLS;
    else if (act == ACT_DOWN) s = s + SAVES_COLS < g->n ? s + SAVES_COLS : s / SAVES_COLS < (g->n - 1) / SAVES_COLS ? g->n - 1 : s;
    if (s >= 0 && s < g->n) V.save = s;
    if (act == ACT_CONFIRM) play(ctx, g);
    else if (act == ACT_SEC) saves_sheet_open(g, 1);
    else if (act == ACT_CTX && !was) V.armed = 1;
    else if (act == ACT_CTX) remove_saves(ctx, g, &g->f[V.save].slot, 1);
}

/* Each tab reads the card when it is first shown. */
static void show(int page, int con) {
    V.page = page;
    if (page == SP_BIOS) games_bios_all_open(con);
    else if (page == SP_SYSTEMS) games_sys_all_open();
    else if (page == SP_ACHV) achv_tab_open();
    else saves_read();
}

static int bios_files(void) { return games_prompt_open() == PROMPT_BIOS_INFO; }   /* one system's files are on screen */

void saves_app_open_bios(app_ctx_t *ctx, int con) {
    g_open_bios = 1; g_open_con = con;
    shell_push(ctx, DOMAIN_SAVES);
}

static void on_action(app_ctx_t *ctx, input_action_t act) {
    const save_game_t *g = saves_game();
    if (bios_files()) { games_prompt_on_action(act); return; }
    if (saves_sheet_shown()) {
        int what = saves_sheet_action(act);
        if (!g || what == SV_NONE) return;
        if (what == SV_PLAY) play(ctx, g);
        else clean_up(ctx, g, what == SV_KEEP10 ? SAVES_KEEP : 0);
        return;
    }
    if (V.page == SP_ACHV && achv_tab_sheet()) { achv_tab_on_action(ctx, act); return; }
    if (V.inside && g) { in_game(ctx, act, g); return; }
    if (act == ACT_BACK) { shell_back(ctx); return; }
    if (act == ACT_L1 || act == ACT_R1) { show((V.page + (act == ACT_R1 ? 1 : SP_COUNT - 1)) % SP_COUNT, -1); return; }
    if (V.page == SP_SYSTEMS) { games_sys_all_on_action(act); return; }
    if (V.page == SP_ACHV) { achv_tab_on_action(ctx, act); return; }
    if (V.page == SP_BIOS) {
        int con = games_bios_all_on_action(act);
        if (con >= 0) games_prompt_bios_info(con);
        return;
    }
    if (!g) return;
    int s = V.game, n = saves_set()->n;
    if (act == ACT_CTX) { V.by_time = !V.by_time; V.game = 0; saves_sort(V.by_time); return; }
    ui_list_nav(act, &s, n, saves_page());
    V.game = s;
    if (act == ACT_CONFIRM) { V.inside = 1; V.save = V.armed = 0; }
    else if (act == ACT_SEC && !saves_sheet_open(g, 0)) shell_toast(ctx, "No quick saves to clean up", 0);
}

/* ---- the screen ---- */

static void on_enter(app_ctx_t *ctx, domain_id_t from) {
    (void)ctx; (void)from;
    memset(&V, 0, sizeof(V));
    saves_sheet_close();
    saves_forget();
    saves_sort(0);
    games_thumbs_flush();
    games_prompt_close();
    show(g_open_bios ? SP_BIOS : SP_SAVES, g_open_con);
    if (g_open_bios && g_open_con >= 0) games_prompt_bios_info(g_open_con);
    g_open_bios = 0;
}

static void on_return(app_ctx_t *ctx, domain_id_t from) {   /* a game was played, or settings: read the card again */
    (void)ctx; (void)from;
    V.armed = 0;
    saves_sheet_close();
    games_thumbs_flush();
    if (V.page == SP_ACHV) achv_off_look();
    else if (V.page != SP_SYSTEMS) show(V.page, V.page == SP_BIOS ? games_bios_all_con() : -1);
}

static void render(app_ctx_t *ctx, SDL_Renderer *r) {
    poll(ctx);
    int sheet = saves_sheet_shown(), files = bios_files(), achv = V.page == SP_ACHV && achv_tab_sheet();
    if (sheet || files || achv) kb_focus_suppress(1);
    saves_draw(ctx, r);
    if (sheet || files || achv) kb_focus_suppress(0);
    if (achv) achv_tab_sheet_render(ctx, r);
    if (sheet) saves_sheet_render(ctx, r, saves_game());
    if (files) { if (!ui_dots()) kb_veil(r, app_theme(ctx), 0, 0, SCREEN_W, ui_content_bot()); games_prompt_render(ctx, r); }
}

static const char *hint_text(const app_ctx_t *ctx) {
    if (saves_sheet_shown()) return saves_sheet_hint();
    if (bios_files()) return "[B] Back";
    if (V.page == SP_BIOS) return shell_hint_home(ctx, "[A] Show files  [B] Back");
    if (V.page == SP_SYSTEMS) return shell_hint_home(ctx, "[B] Back");
    if (V.page == SP_ACHV) return achv_tab_sheet() ? achv_tab_hint() : shell_hint_home(ctx, achv_tab_hint());
    const save_game_t *g = saves_game();
    if (!g) return shell_hint_home(ctx, "[B] Back");
    if (!V.inside) return shell_hint_home(ctx, V.by_time ? "[A] Open  [X] Biggest first  [Y] Clean up  [B] Back" : "[A] Open  [X] Last played first  [Y] Clean up  [B] Back");
    if (V.armed) return "[X] Delete  [B] Back";
    return g->rom && g->folder[0] ? "[A] Play from here  [X] Delete  [Y] Clean up  [B] Back" : "[X] Delete  [Y] Clean up  [B] Back";
}

static const char *hint_meta(const app_ctx_t *ctx) {
    static char m[32];
    const save_game_t *g = saves_game();
    (void)ctx;
    if (saves_sheet_shown() || bios_files()) return NULL;
    if (V.page == SP_BIOS) { int n, at = games_bios_all_at(&n); snprintf(m, sizeof(m), ui_dots() ? "%d of %d" : "%d / %d", at + 1, n); return n > 0 ? m : NULL; }
    if (V.page == SP_SYSTEMS) { int n, at = games_sys_all_at(&n); snprintf(m, sizeof(m), ui_dots() ? "%d of %d" : "%d / %d", at + 1, n); return m; }
    if (V.page == SP_ACHV) { int n, at = achv_tab_at(&n); snprintf(m, sizeof(m), ui_dots() ? "%d of %d" : "%d / %d", at + 1, n); return n > 0 && !achv_tab_sheet() ? m : NULL; }
    if (!g) return NULL;
    snprintf(m, sizeof(m), ui_dots() ? "%d of %d" : "%d / %d", (V.inside ? V.save : V.game) + 1, V.inside ? g->n : saves_set()->n);
    return m;
}

static const char *breadcrumb(const app_ctx_t *ctx) {
    static char b[128];
    const save_game_t *g = saves_game();
    (void)ctx;
    if (!V.inside || !g) return "Emulation settings";
    snprintf(b, sizeof(b), "Save states / %s", g->title);
    return b;
}

static int bare(const app_ctx_t *ctx) { (void)ctx; return ui_dots(); }
static int modal_open(const app_ctx_t *ctx) { (void)ctx; return saves_sheet_shown() || bios_files() || (V.page == SP_ACHV && achv_tab_sheet()); }

static const screen_vtable_t g_vtable = {
    .id = DOMAIN_SAVES,
    .name = "Emulation settings",
    .on_enter = on_enter,
    .on_action = on_action,
    .render = render,
    .hint_text = hint_text,
    .breadcrumb = breadcrumb,
    .modal_open = modal_open,
    .hint_meta = hint_meta,
    .bare = bare,
    .on_return = on_return,
};

const screen_vtable_t *saves_app_vtable(void) { return &g_vtable; }
