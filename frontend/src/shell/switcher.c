/* SPDX-License-Identifier: AGPL-3.0-only */
/* App switcher (HOME held 0.6 s, docs/ux/03-system-flows-and-states.md
 * "Home button"). The shell notes which app is on top every loop; the switcher
 * lists the 4 most recent apps other than the current one as static rows
 * (app icon, name, one line of context: the paused game, the track, the book).
 * No thumbnails, nothing animates. D-pad + A jumps (Home stays under it for B),
 * B / HOME / MENU closes. */
#include "shell/shell_dots.h"
#include "core/kb.h"
#include "core/ui.h"
#include "core/recents.h"
#include "core/sfx.h"
#include "core/sprite.h"
#include "core/kb_form.h"
#include "domains/games/game_overlay_screen.h"
#include "domains/media/media_session.h"

#include <stdio.h>
#include <string.h>

enum { APP_GAME, APP_MUSIC, APP_VIDEO, APP_READER, APP_PHOTOS, APP_FILES, APP_SETTINGS, APP_SEARCH, APP_N, APP_NONE = -1 };
#define SHOW_MAX 4
#define ROW_H    72
#define PANEL_W  640
#define PANEL_X  ((SCREEN_W - PANEL_W) / 2)

static const struct { const char *name; int icon; domain_id_t dom; } k_app[APP_N] = {
    {"Games", APPICON_GAMES, DOMAIN_GAMES},     {"Music", APPICON_MUSIC, DOMAIN_MEDIA},
    {"Video", APPICON_VIDEO, DOMAIN_MEDIA},     {"Reader", APPICON_READER, DOMAIN_EBOOK},
    {"Photos", APPICON_PHOTOS, DOMAIN_PHOTOS},  {"Files", APPICON_FILES, DOMAIN_FILES},
    {"Settings", APPICON_SETTINGS, DOMAIN_SETTINGS}, {"Search", APPICON_SEARCH, DOMAIN_SEARCH},
};

static int g_mru[APP_N], g_nmru;      /* most recent first */
static int g_show[SHOW_MAX], g_nshow, g_sel, g_open;

static int app_of(const app_ctx_t *ctx) {
    switch (ctx->current) {
    case DOMAIN_GAMES: case DOMAIN_COVERS: case DOMAIN_SAVES: return APP_GAME;
    case DOMAIN_MEDIA:    return media_session_tab() == MEDIA_TAB_VIDEO ? APP_VIDEO : APP_MUSIC;
    case DOMAIN_EBOOK:    return APP_READER;
    case DOMAIN_PHOTOS:   return APP_PHOTOS;
    case DOMAIN_FILES:    return APP_FILES;
    case DOMAIN_SETTINGS: return APP_SETTINGS;
    case DOMAIN_SEARCH:   return APP_SEARCH;
    default:              return APP_NONE;
    }
}

void switcher_note(const app_ctx_t *ctx) {
    int a = app_of(ctx);
    if (a == APP_NONE || (g_nmru > 0 && g_mru[0] == a)) return;
    int i = 0;
    while (i < g_nmru && g_mru[i] != a) ++i;
    if (i == g_nmru && g_nmru < APP_N) ++g_nmru;
    if (i >= g_nmru) i = g_nmru - 1;
    memmove(&g_mru[1], &g_mru[0], (size_t)i * sizeof(int));
    g_mru[0] = a;
}

int switcher_open(void) { return g_open; }
void switcher_close(void) { g_open = 0; }

/* 0 = nothing to show (the caller toasts). */
int switcher_show(app_ctx_t *ctx) {
    int cur = app_of(ctx);
    g_nshow = 0;
    for (int i = 0; i < g_nmru && g_nshow < SHOW_MAX; ++i)
        if (g_mru[i] != cur) g_show[g_nshow++] = g_mru[i];
    g_sel = 0;
    g_open = g_nshow > 0;
    if (g_open) ctx->quick_open = 0;
    return g_open;
}

static void jump(app_ctx_t *ctx, int app) {
    g_open = 0;
    if (app == APP_MUSIC) media_session_set_tab(MEDIA_TAB_MUSIC);
    else if (app == APP_VIDEO) media_session_set_tab(MEDIA_TAB_VIDEO);
    ctx->current = DOMAIN_HOME;   /* stack = [home]: B from the app lands on Home */
    ctx->sp = 0;
    shell_push(ctx, k_app[app].dom);
}

void switcher_action(app_ctx_t *ctx, input_action_t act) {
    if (act == ACT_UP && g_sel > 0) { --g_sel; sfx_play(SFX_NAVIGATE); }
    else if (act == ACT_DOWN && g_sel < g_nshow - 1) { ++g_sel; sfx_play(SFX_NAVIGATE); }
    else if (act == ACT_CONFIRM) { sfx_play(SFX_CONFIRM); jump(ctx, g_show[g_sel]); }
    else if (act == ACT_BACK || act == ACT_QUICK || act == ACT_HOME || act == ACT_HOME_LONG) { sfx_play(SFX_BACK); g_open = 0; }
}

const char *switcher_hint(void) { return "[Up/Down] Choose  [A] Open  [B] Close"; }

static const char *last_recent(rec_cat_t cat) {
    int n = 0;
    const recent_item_t *it = recents_list(&n);
    for (int i = 0; i < n; ++i) if (it[i].cat == cat) return it[i].title;
    return NULL;
}

static void context_line(int app, char *out, size_t cap) {
    const char *t = NULL;
    out[0] = '\0';
    switch (app) {
    case APP_GAME:
        if (game_overlay_running()) { t = last_recent(REC_GAME); snprintf(out, cap, "paused%s%s", t ? " \xC2\xB7 " : "", t ? t : ""); }
        else snprintf(out, cap, "library");
        return;
    case APP_MUSIC: t = media_session_status()->title[0] ? media_session_status()->title : NULL; break;
    case APP_VIDEO: t = last_recent(REC_VIDEO); break;
    case APP_READER: t = last_recent(REC_BOOK); break;
    default: break;
    }
    if (t) snprintf(out, cap, "%s", t);
}

int switcher_row(int i, const char **name, char *sub, size_t cap, int *sel) {
    if (i >= g_nshow) return -1;
    *name = k_app[g_show[i]].name;
    *sel = g_sel;
    context_line(g_show[i], sub, cap);
    if (sub[0] == 'p' && !strncmp(sub, "paused \xC2\xB7 ", 10)) { memmove(sub, sub + 10, strlen(sub + 10) + 1); }   /* the paused game says it with its name */
    else if (!strcmp(sub, "paused") || !strcmp(sub, "library")) sub[0] = (char)(sub[0] - 32);
    return g_show[i];
}

void switcher_render(app_ctx_t *ctx, SDL_Renderer *r) {
    static kb_sheet_t mo;   /* rises on open (MO_SHEET) */
    int dy = kb_sheet_dy(&mo, g_open);
    if (!g_open) return;
    if (ui_dots()) { switcher_dots(ctx, r); return; }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = ctx->font;
    const ui_metrics_t *m = ui_m();
    int con = m->console, rh = con ? m->row_h : ROW_H, rg = con ? m->row_gap : 4, pw = con ? 800 : PANEL_W;
    int px = (SCREEN_W - pw) / 2, head = con ? 96 : 84, ip = con ? 48 : 36;
    int tp = con ? m->primary_px : 22, sp = con ? m->meta_px : 18;
    int foot = ctx->fullscreen ? (con ? 72 : 56) : 0;   /* no hint bar under a fullscreen game: chips in the panel */
    int h = head + g_nshow * (rh + rg) + 16 + foot;
    int y = (SCREEN_H - HINTBAR_H - h) / 2 + 8 + dy;
    kb_panel(r, th, px, y, pw, h);
    font_draw(f, r, "Switch app", px + 28, kb_ty(y + (con ? 50 : 44), ui_title_px()), ui_title_px(),
              FONT_SEMIBOLD, th->text);
    font_draw_right(f, r, "Recent apps", px + pw - 28, kb_ty(y + (con ? 50 : 44), ui_meta_px()),
                    ui_meta_px(), FONT_MEDIUM, th->muted);
    sprite_appicon_colors_t ac = sprite_appicon_theme(th);
    for (int i = 0; i < g_nshow; ++i) {
        int app = g_show[i], ry = y + head + i * (rh + rg), x = px + 12, w = pw - 24, foc = i == g_sel;
        kb_list_row(r, th, x, ry, w, rh, foc);
        if (con && kb_row_focused(foc)) draw_rrect(r, x + 14, ry + (rh - 64) / 2, 64, 64, 18, th->inv_fg);
        sprite_appicon(r, k_app[app].icon, ip, x + (con ? 22 : 20), ry + (rh - ip) / 2, &ac);
        char sub[160];
        context_line(app, sub, sizeof(sub));
        int tx = x + (con ? 96 : 76), tw = w - (tx - x) - 20, cy = ry + rh / 2;
        SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
        if (sub[0]) {
            font_draw(f, r, k_app[app].name, tx, kb_ty(cy - (con ? 16 : 12), tp), tp, FONT_SEMIBOLD, fg);
            font_draw_ellipsis(f, r, sub, tx, kb_ty(cy + (con ? 20 : 15), sp), tw, sp, FONT_MEDIUM, mu);
        } else {
            font_draw(f, r, k_app[app].name, tx, kb_ty(cy, tp), tp, FONT_SEMIBOLD, fg);
        }
    }
    if (foot) shell_draw_hints(ctx, r, px + 28, y + h - foot + 4, px + pw - 28, switcher_hint());
}
