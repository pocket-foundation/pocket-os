/* SPDX-License-Identifier: AGPL-3.0-only */
/* Covers: the options, one list under three headings. One quiet line under the
 * list says what the focused one does. */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/covers_priv.h"
#include "domains/games/covers_dots.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

typedef enum { O_HEAD = 0, O_KIND, O_COVER, O_SCOPE, O_AGAIN, O_DETAIL, O_HASH, O_REGION, O_UNSURE, O_HELP } opt_t;
static const struct { opt_t o; int arg; const char *label, *help; } OPT[] = {
    {O_HEAD, 0, "Pictures", ""},
    {O_KIND, 0, "Box art", "The front of the box"},
    {O_KIND, 1, "Screenshots", "The game while it is played"},
    {O_KIND, 2, "Title screens", "The first screen of the game"},
    {O_COVER, 0, "Cover shows", "The picture the games show first"},
    {O_SCOPE, 0, "Which games", "Replacing never touches pictures you picked or copied yourself"},
    {O_HEAD, 0, "Details", ""},
    {O_AGAIN, 0, "Get the details again", "Year, maker, genre and players of every game are looked up again"},
    {O_DETAIL, 0, "Game names", "The proper title instead of the file name"},
    {O_DETAIL, 1, "Tidy file names", "Hides tags like (USA) when there is no better name. Files stay as they are"},
    {O_DETAIL, 2, "Year and publisher", "Release date, developer and publisher"},
    {O_DETAIL, 3, "Genre", "Platform, puzzle, role playing and so on"},
    {O_DETAIL, 4, "Players", "How many can play"},
    {O_HEAD, 0, "Matching", ""},
    {O_HASH, 0, "Match by file", "Reads the game itself, so an oddly named file is found too"},
    {O_REGION, 0, "Region", "Which box to prefer when a game came out in several regions"},
    {O_UNSURE, 0, "Similar names", "Ask me first: they wait under To fix until you say yes"},
    {O_HELP, 0, "How games are matched", "What counts as the same game"},
};
#define N ((int)(sizeof(OPT) / sizeof(OPT[0])))

static const char *const k_reg[] = {"us,eu,wor,jp", "eu,wor,us,jp", "jp,wor,us,eu", "wor,us,eu,jp"};
static const char *const k_reg_label[] = {"USA first", "Europe first", "Japan first", "World first"};
static const char *const k_cover[] = {"Box art", "Screenshot", "Title screen"};
static const char *const k_scope[] = {"Only missing", "Not found ones too", "Replace everything"};

static int region(void) {
    for (int i = 0; i < 4; ++i) if (!strcmp(k_reg[i], art_conf()->region)) return i;
    return 0;
}

/* 0 / 1 for a switch, else -1 and the words. */
static int value(int i, const char **v) {
    const art_conf_t *c = art_conf();
    *v = "";
    switch (OPT[i].o) {
    case O_KIND:   return (art_pref_kinds() >> OPT[i].arg) & 1u;
    case O_DETAIL: return (c->details >> OPT[i].arg) & 1u;
    case O_HASH:   return c->hash;
    case O_COVER:  *v = k_cover[art_pref_cover()]; break;
    case O_SCOPE:  *v = k_scope[art_pref_scope()]; break;
    case O_AGAIN:  *v = "Covers are kept"; break;
    case O_REGION: *v = k_reg_label[region()]; break;
    case O_UNSURE: *v = c->ask_unsure ? "Ask me first" : "Use them"; break;
    case O_HELP:   *v = "\xE2\x80\xBA"; break;
    default: break;
    }
    return -1;
}

int cov_opt_row(int i, const char **label, const char **v, const char **help, int *on) {
    if (i < 0 || i >= N) return -1;
    *label = OPT[i].label;
    *help = OPT[i].help;
    *on = value(i, v);
    if (OPT[i].o == O_HELP) *v = "";
    return OPT[i].o == O_HEAD ? 0 : OPT[i].o == O_HELP ? 3 : *on >= 0 ? 2 : 1;
}

void cov_opts_draw(app_ctx_t *ctx, SDL_Renderer *r) {
    static int first;
    static kb_slide_t slide;
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = ui_console(), rh = con ? ui_px(72) : 54, gap = 6, y0 = con ? 146 : 132, px = con ? ui_px(24) : 20, sp = con ? ui_px(20) : 17;
    int hp = con ? ui_px(20) : 16, foot = ui_content_bot() - hp - 20, vis = ui_rows_fit(foot - 6 - y0, rh, gap), pitch = rh + gap;
    if (g_cv.opt < 1) g_cv.opt = 1;
    int want = OPT[g_cv.opt - 1].o == O_HEAD ? g_cv.opt - 1 : g_cv.opt, was = first;   /* its heading comes along */
    ui_scroll_follow(&first, want, vis, N);
    ui_scroll_follow(&first, g_cv.opt, vis, N);
    if (was != first) kb_slide_jump(&slide);
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = first; i < N && i < first + vis; ++i) {
            int y = y0 + (i - first) * pitch, cy = y + rh / 2, foc = i == g_cv.opt && !kb_focus_suppressed();
            const char *v;
            if (OPT[i].o == O_HEAD) {
                if (pass) font_draw(f, r, OPT[i].label, 42, kb_ty(y + rh - hp / 2 - 12, hp), hp, FONT_MEDIUM, th->muted);
                continue;
            }
            if (!pass) { kb_row(r, th, 32, y, 960, rh, 0); continue; }
            int on = value(i, &v);
            font_draw(f, r, OPT[i].label, 56, kb_ty(cy, px), px, FONT_SEMIBOLD, kb_row_fg(th, foc));
            if (on >= 0) kb_toggle(r, th, 968 - kb_toggle_w(), cy - kb_toggle_h() / 2, on);
            else font_draw_right(f, r, v, 968, kb_ty(cy, sp), sp, FONT_MEDIUM, kb_row_muted(th, foc));
        }
        if (!pass) kb_focus_slide(r, th, &slide, 32, y0 + (g_cv.opt - first) * pitch, 960, rh);
    }
    font_draw_ellipsis(f, r, OPT[g_cv.opt].help, 42, kb_ty(foot + hp / 2 + 4, hp), 940, hp, FONT_MEDIUM, th->muted);
}

/* The job reads its choices when it starts and when it goes on. */
static int locked(app_ctx_t *ctx, int whole_job) {
    if (art_job_running()) { shell_toast(ctx, "Pause first to change this", 0); return 1; }
    if (whole_job && art_job_exists()) { shell_toast(ctx, "Stop getting covers first", 0); return 1; }
    return 0;
}

static void change(app_ctx_t *ctx, int i, int dir) {
    const art_conf_t *c = art_conf();
    unsigned k = art_pref_kinds();
    switch (OPT[i].o) {
    case O_KIND:
        if (locked(ctx, 1)) return;
        if (!(k ^ (1u << OPT[i].arg))) { shell_toast(ctx, "Keep at least one kind of picture", 0); return; }
        art_pref_set(k ^ (1u << OPT[i].arg), art_pref_scope());
        break;
    case O_COVER:  art_pref_set_cover((art_pref_cover() + 3 + dir) % 3); break;
    case O_SCOPE:  if (!locked(ctx, 1)) art_pref_set(k, (art_pref_scope() + 3 + dir) % 3); break;
    case O_DETAIL: if (!locked(ctx, 0)) art_conf_set_details(c->details ^ (1u << OPT[i].arg)); break;
    case O_HASH:   if (!locked(ctx, 0)) art_conf_set("hash", c->hash ? "0" : "1"); break;
    case O_REGION: if (!locked(ctx, 0)) art_conf_set("region", k_reg[(region() + 4 + dir) % 4]); break;
    case O_UNSURE: if (!locked(ctx, 0)) art_conf_set("unsure", c->ask_unsure ? "use" : "ask"); break;
    default: break;
    }
}

void cov_opts_action(app_ctx_t *ctx, input_action_t act) {
    if (g_cv.opt < 1) g_cv.opt = 1;
    int i = g_cv.opt, d = act == ACT_UP ? -1 : act == ACT_DOWN ? 1 : 0;
    if (d) {
        do i += d; while (i > 0 && i < N && OPT[i].o == O_HEAD);
        if (i > 0 && i < N) g_cv.opt = i;
        return;
    }
    opt_t o = OPT[i].o;
    int pick = o == O_COVER || o == O_SCOPE || o == O_REGION || o == O_UNSURE;
    if ((act == ACT_LEFT || act == ACT_RIGHT) && pick) { change(ctx, i, act == ACT_LEFT ? -1 : 1); return; }
    if (act != ACT_CONFIRM) return;
    if (o == O_HELP) cov_sheet_ask(CH_HELP, NULL);
    else if (o != O_AGAIN) change(ctx, i, 1);
    else if (art_job_exists()) shell_toast(ctx, "Stop getting covers first", 0);
    else if (!art_details_wanted()) shell_toast(ctx, "Turn on a detail first: year, genre or players", 0);
    else cov_sheet_ask(CH_ASK_DETAILS, NULL);
}

const char *cov_opts_hint(void) {
    opt_t o = OPT[g_cv.opt < 1 ? 1 : g_cv.opt].o;
    return o == O_HELP ? "[A] Open  [B] Back" : o == O_AGAIN ? "[A] Get again  [B] Back" : "[A] Change  [B] Back";
}
