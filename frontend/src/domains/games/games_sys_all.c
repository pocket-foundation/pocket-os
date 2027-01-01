/* SPDX-License-Identifier: AGPL-3.0-only */
/* Systems: the list of what PocketOS plays, with the emulator and the folder
 * for the games of each (user decision 2026-12-26). Straight from the system
 * table (games_systems.c), so it can never say something else than what runs.
 * Under each emulator its version (user request 2026-12-27, games_corever.c).
 * The line at the bottom names the kinds of files the focused system opens. */
#include "domains/games/games_sys_all.h"
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_icons.h"
#include "domains/games/games_library.h"
#include "core/kb.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

static int  g_sel, g_top, g_vis = 1;
static char g_have[GAMES_CON_COUNT];

void games_sys_all_open(void) {
    g_sel = g_top = 0;
    for (int c = 0; c < GAMES_CON_COUNT; ++c)
        g_have[c] = games_lib_console(c)->launch == GAME_LAUNCH_PORT || games_lib_core_ready(c);
}

void games_sys_all_on_action(input_action_t act) {
    ui_list_nav(act, &g_sel, GAMES_CON_COUNT, g_vis);
}

int games_sys_all_at(int *n) { *n = GAMES_CON_COUNT; return g_sel; }

static void kinds(const char *exts, char *out, size_t cap) {   /* ".gba|.zip" -> "gba, zip" */
    size_t n = 0;
    out[0] = '\0';
    for (const char *p = exts; *p && n + 3 < cap; ++p) {
        if (*p == '.') continue;
        if (*p == '|') { out[n++] = ','; out[n++] = ' '; }
        else out[n++] = *p;
        out[n] = '\0';
    }
}

void games_sys_all_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th) {
    const ui_metrics_t *m = ui_m();
    int con = ui_console(), x = 32, w = 960, rh = m->row_h_sm, pitch = rh + m->row_gap, y0 = con ? 152 : 142;
    int foot = m->meta_px + 16, sp = m->secondary_px, mid = x + 440, dir_x = x + 650;
    g_vis = (ui_content_bot() - foot - 8 - y0 + m->row_gap) / pitch;
    if (g_vis < 1) g_vis = 1;
    ui_scroll_follow(&g_top, g_sel, g_vis, GAMES_CON_COUNT);
    for (int i = g_top, y = y0; i < GAMES_CON_COUNT && i < g_top + g_vis; ++i, y += pitch) {
        const game_console_t *c = games_lib_console(i);
        int foc = i == g_sel && !kb_focus_suppressed(), cy = y + rh / 2;
        SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
        char dir[48];
        snprintf(dir, sizeof(dir), "roms/%s", c->folder);
        kb_row(r, th, x, y, w, rh, foc);
        games_icon_draw_box(r, games_icon_for_con(i), 72, 32, x + 16, cy - 16, fg);
        font_draw_ellipsis(f, r, c->full_name, x + 104, kb_ty(cy, m->primary_px), mid - x - 120, m->primary_px, FONT_SEMIBOLD, fg);
        const char *ver = g_have[i] ? games_core_version(c->core_so) : "";
        int up = ver[0] ? (m->meta_px + 6) / 2 : 0;   /* two lines: the emulator, its version */
        font_draw_ellipsis(f, r, g_have[i] ? c->core_name : "Not installed", mid, kb_ty(cy - up, sp), dir_x - mid - 16, sp, FONT_MEDIUM, mu);
        if (up) font_draw_ellipsis(f, r, ver, mid, kb_ty(cy + (sp + 6) / 2, m->meta_px), dir_x - mid - 16, m->meta_px, FONT_REGULAR, mu);
        font_draw_ellipsis(f, r, dir, dir_x, kb_ty(cy, sp), x + w - 20 - dir_x, sp, FONT_SEMIBOLD, fg);
    }
    char k[128], t[200];
    kinds(games_lib_console(g_sel)->exts, k, sizeof(k));
    if (games_lib_console(g_sel)->launch == GAME_LAUNCH_PORT) snprintf(t, sizeof(t), "PortMaster puts its games here for you");
    else snprintf(t, sizeof(t), "Copy games to roms/%s on the card \xC2\xB7 file types: %s", games_lib_console(g_sel)->folder, k);
    font_draw_ellipsis(f, r, t, x + 6, ui_content_bot() - foot, w - 12, m->meta_px, FONT_REGULAR, th->muted);
}

void games_sys_all_dots(const dk_t *k) {
    const theme_t *th = k->th;
    int h = ui_px(74) < 92 ? ui_px(74) : 92, n = 0;
    char v[32], s[200];
    g_vis = (DK_BOT - 74) / (h + 4);
    ui_scroll_follow(&g_top, g_sel, g_vis, GAMES_CON_COUNT);
    for (int i = g_top; i < GAMES_CON_COUNT && i < g_top + g_vis; ++i) {
        const game_console_t *c = games_lib_console(i);
        games_lib_roms(i, &n);
        snprintf(v, sizeof(v), "%d", n);
        dk_row(k, (SDL_Rect){12, 74 + (i - g_top) * (h + 4), 622, h}, &(dk_row_t){.label = c->full_name, .sub = g_have[i] ? c->core_name : "Not installed", .value = n ? v : NULL}, i == g_sel, i == GAMES_CON_COUNT - 1);
    }
    const game_console_t *c = games_lib_console(g_sel);
    const int x = 668, w = 328;
    float p = 17;
    dk_tile(k, (SDL_Rect){646, 76, 372, 622});
    while (p > 5 && dots_caps_w(c->tag, p) > w + 8) p -= 0.5f;
    dots_caps(k->r, c->tag, 664, 104, p, th->text, DOTS_LEFT);
    int y = 104 + (int)(7 * p) + 24;
    y += dk_title(k, c->full_name, x, y, w, 38, 26, 2, th->text) + 26 + ui_px(20) / 2;
    games_lib_roms(g_sel, &n);
    snprintf(v, sizeof(v), "%d", n);
    snprintf(s, sizeof(s), "roms/%s", c->folder);
    dk_fact(k, x, y, w, "Emulator", g_have[g_sel] ? c->core_name : "Not installed");
    y += ui_px(42);
    const char *ver = g_have[g_sel] ? games_core_version(c->core_so) : "";
    if (ver[0]) { dk_fact(k, x, y, w, "Version", ver); y += ui_px(42); }
    dk_fact(k, x, y, w, "Folder", s);
    y += ui_px(42);
    dk_fact(k, x, y, w, "Games", v);
    y += ui_px(42);
    char kd[128];
    kinds(c->exts, kd, sizeof(kd));
    if (c->launch == GAME_LAUNCH_PORT) snprintf(s, sizeof(s), "PortMaster puts its games here for you");
    else snprintf(s, sizeof(s), "Plays %s", kd);
    dk_text(k, s, x, y, w, 19, (690 - y) / (ui_px(19) + 7), FONT_MEDIUM, th->muted);
}
