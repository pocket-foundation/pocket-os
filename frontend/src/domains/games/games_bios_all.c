/* SPDX-License-Identifier: AGPL-3.0-only */
/* BIOS files: every system that uses them, whether or not it has games yet, so
 * the card can be prepared in one go (user decision 2026-12-13). A tab of
 * Emulation settings (saves_app.c); A on a system opens its bios sheet (what is
 * expected and what is found). Statuses are computed once on open (stat +
 * cached MD5, games_bios.c), never per frame. */
#include "domains/games/games_bios_all.h"
#include "domains/games/games_bios.h"
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_icons.h"
#include "domains/games/games_library.h"
#include "domains/games/games_ui.h"
#include "core/kb.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

typedef struct { int con, miss, bad, opt_miss; char files[96]; } bsys_t;   /* files: the names it looks for */
static bsys_t g_sys[GAMES_CON_COUNT];
static int      g_n, g_sel, g_top, g_ready, g_vis = 1;

static void summarise(int i) {
    const bios_group_t *gs[8];
    int n = games_bios_groups(games_lib_console(g_sys[i].con)->folder, gs, 8);
    size_t at = 0;
    g_sys[i].files[0] = '\0';
    for (int k = 0; k < n; ++k)
        for (int j = 0; j < BIOS_MAX_FILES && gs[k]->files[j].name && at < sizeof(g_sys[0].files) - 1; ++j)
            at += (size_t)snprintf(g_sys[i].files + at, sizeof(g_sys[0].files) - at, "%s%s", at ? ", " : "", gs[k]->files[j].name);
    for (int k = 0; k < n; ++k) {
        int nf = 0, ok = 0, bad = 0, miss = 0;
        for (; nf < BIOS_MAX_FILES && gs[k]->files[nf].name; ++nf) {
            int st = games_bios_file_status(gs[k], nf, NULL);
            ok += st == BIOS_OK; bad += st == BIOS_BAD; miss += st == BIOS_MISSING;
        }
        if (gs[k]->exts) continue;   /* only some files of that system need it: its games start without */
        if (gs[k]->need == BIOS_OPTIONAL) g_sys[i].opt_miss += ok == 0;
        else if (gs[k]->need == BIOS_ANY) { if (!ok) { if (bad) ++g_sys[i].bad; else ++g_sys[i].miss; } }
        else { g_sys[i].miss += miss; g_sys[i].bad += bad; }
    }
}

void games_bios_all_open(int con) {
    g_n = 0; g_sel = 0; g_top = 0; g_ready = 0;
    for (int c = 0; c < GAMES_CON_COUNT; ++c) {
        const bios_group_t *gs[1];
        if (games_bios_groups(games_lib_console(c)->folder, gs, 1) <= 0) continue;
        g_sys[g_n].con = c; g_sys[g_n].miss = g_sys[g_n].bad = g_sys[g_n].opt_miss = 0;
        summarise(g_n);
        g_ready += !g_sys[g_n].miss && !g_sys[g_n].bad;
        ++g_n;
    }
    /* problems first (missing, then doesn't match), then ready; stable, so systems keep their order (GM-21) */
    for (int i = 1; i < g_n; ++i)
        for (int j = i; j > 0; --j) {
            int a = g_sys[j - 1].miss ? 0 : g_sys[j - 1].bad ? 1 : 2, b = g_sys[j].miss ? 0 : g_sys[j].bad ? 1 : 2;
            if (a <= b) break;
            bsys_t t = g_sys[j]; g_sys[j] = g_sys[j - 1]; g_sys[j - 1] = t;
        }
    for (int i = 0; i < g_n; ++i) if (g_sys[i].con == con) g_sel = i;
}

int games_bios_all_on_action(input_action_t act) {
    if (act == ACT_CONFIRM) return games_bios_all_con();
    ui_list_nav(act, &g_sel, g_n, g_vis);
    return -1;
}

int games_bios_all_con(void) { return g_n > 0 ? g_sys[g_sel].con : -1; }
int games_bios_all_at(int *n) { *n = g_n; return g_sel; }

static const char *status(int i, char *buf, size_t cap) {
    if (g_sys[i].miss) snprintf(buf, cap, "%d missing", g_sys[i].miss);
    else if (g_sys[i].bad) snprintf(buf, cap, "Doesn't match");
    else snprintf(buf, cap, "Ready");   /* an optional bios not added: the built-in one runs, so ready */
    return buf;
}

static void where(char *out, size_t cap) {
    char dir[440], card[96];
    games_bios_dir(dir, sizeof(dir));
    char *sl = strrchr(dir, '/');
    const char *b = NULL;
    if (sl) { *sl = '\0'; b = strrchr(dir, '/'); }
    kb_upper(card, sizeof(card), b ? b + 1 : "");
    snprintf(out, cap, "Copy files to %s%sbios. Names must match exactly", card, card[0] ? "/" : "");
}

void games_bios_all_dots(const dk_t *k) {
    int h = ui_px(74) < 92 ? ui_px(74) : 92, px = ui_px(19), foot = DK_BOT - 8 - px / 2;
    char st[32], s[200];
    g_vis = (foot - px / 2 - 8 - 74) / (h + 4);
    ui_scroll_follow(&g_top, g_sel, g_vis, g_n);
    for (int i = g_top; i < g_n && i < g_top + g_vis; ++i) {
        const bsys_t *b = &g_sys[i];
        int foc = i == g_sel, warn = b->miss || b->bad;
        SDL_Rect q = {12, 74 + (i - g_top) * (h + 4), 1000, h};
        gd_ink_t c = gd_ink(k, foc);
        dk_row(k, q, &(dk_row_t){.label = games_lib_console(b->con)->full_name, .sub = b->files, .value = status(i, st, sizeof(st)), .art_w = 50}, foc, i == g_n - 1);
        if (warn) gd_plus(k, q.x + 36, q.y + h / 2, 2.6f, c.ink);
        else dots_pic(k->r, "tick", q.x + 36, q.y + h / 2, 2.6f, c.ink, DOTS_CENTER);
    }
    int rx = 1000;
    snprintf(s, sizeof(s), "%d of %d ready", g_ready, g_n);
    gd_right(k, s, rx, foot, px, FONT_MEDIUM, k->th->muted);
    rx -= font_measure(k->f, s, px, FONT_MEDIUM) + 20;
    where(s, sizeof(s));
    font_draw_ellipsis(k->f, k->r, s, 30, kb_ty(foot, px), rx - 30, px, FONT_MEDIUM, k->th->muted);
}

void games_bios_all_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th) {
    const ui_metrics_t *m = ui_m();
    char sub[48];
    snprintf(sub, sizeof(sub), "%d of %d systems ready", g_ready, g_n);
    int con = ui_console(), x = 32, w = 960, rh = m->row_h_sm, pitch = rh + m->row_gap, y0 = con ? 152 : 142;
    if (!gui_tabs_room(f, sub, m->meta_px)) snprintf(sub, sizeof(sub), "%d / %d", g_ready, g_n);
    if (gui_tabs_room(f, sub, m->meta_px)) font_draw_right(f, r, sub, x + w, kb_ty(con ? 114 : 102, m->meta_px), m->meta_px, FONT_MEDIUM, th->muted);   /* beside the tabs */
    int foot = m->meta_px + 16;
    g_vis = (ui_content_bot() - foot - 8 - y0 + m->row_gap) / pitch;
    if (g_vis < 1) g_vis = 1;
    ui_scroll_follow(&g_top, g_sel, g_vis, g_n);
    for (int i = g_top, y = y0; i < g_n && i < g_top + g_vis; ++i, y += pitch) {
        int foc = i == g_sel && !kb_focus_suppressed(), cy = y + rh / 2;
        SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
        kb_row(r, th, x, y, w, rh, foc);
        games_icon_draw_box(r, games_icon_for_con(g_sys[i].con), 72, 32, x + 16, cy - 16, fg);
        char name[64], st[24];
        snprintf(name, sizeof(name), "%s", games_lib_console(g_sys[i].con)->full_name);
        status(i, st, sizeof(st));
        int warn = g_sys[i].miss || g_sys[i].bad, sw = font_measure(f, st, m->secondary_px, FONT_BOLD), rx = x + w - 24;
        if (warn && !kb_row_focused(foc)) {   /* yellow chip, never red (status stickers rule) */
            int ch = m->secondary_px + 14;
            draw_rrect(r, rx - sw - 24, cy - ch / 2, sw + 24, ch, 12, th->play);
            font_draw_center(f, r, st, rx - sw / 2 - 12, kb_ty(cy, m->secondary_px), m->secondary_px, FONT_BOLD, th->play_fg);
            sw += 12;
        } else {
            SDL_Color sc = foc ? fg : th->esc_ink;
            (void)mu;
            font_draw_right(f, r, st, rx, kb_ty(cy, m->secondary_px), m->secondary_px, FONT_BOLD, sc);
        }
        font_draw_ellipsis(f, r, name, x + 104, kb_ty(cy, m->primary_px), rx - sw - 24 - (x + 104), m->primary_px,
                           FONT_SEMIBOLD, fg);
    }
    char dir[440], card[96];
    games_bios_dir(dir, sizeof(dir));   /* "SD1/bios/" */
    char *sl = strrchr(dir, '/');
    const char *b = NULL;
    if (sl) { *sl = '\0'; b = strrchr(dir, '/'); }
    kb_upper(card, sizeof(card), b ? b + 1 : "");
    char foot_t[200];
    snprintf(foot_t, sizeof(foot_t), "Copy files to %s%sbios/ \xC2\xB7 names must match exactly", card, card[0] ? "/" : "");
    font_draw_ellipsis(f, r, foot_t, x + 6, ui_content_bot() - foot, w - 12, m->meta_px, FONT_REGULAR, th->muted);
}
