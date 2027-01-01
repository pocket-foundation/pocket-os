/* SPDX-License-Identifier: AGPL-3.0-only */
/* Covers in the new look: the job as a hundred dots with the picture that came last, the systems with what they lack,
 * and the games that wait for the user (covers_app.h). The options and what opens over it are in covers_dots_sheet.c. */
#include "domains/games/covers_dots.h"
#include "domains/games/games_cover.h"

#include <stdio.h>
#include <string.h>

#define LX 12
#define LW 622
static const SDL_Rect SIDE = {646, 76, 372, 622};
static cov_row_t g_rows[COV_ROWS];
static int       g_first;

static int rh(void) { return ui_px(74) < 92 ? ui_px(74) : 92; }
static int small(void) { return ui_px(46) < 56 ? ui_px(46) : 56; }
static int small_vis(void) { return (690 - 548) / small(); }

static int rows_first(int *first, int sel, int n) {
    int vis = (DK_BOT - 74) / (rh() + 4);
    ui_scroll_follow(first, sel, vis, n);
    return vis;
}

void cov_dots_scroll(int d) {
    int n = cov_rows(g_rows), max = n - small_vis(), to = g_first + d;
    if (max > 0) g_cv.scroll = to < 0 ? 0 : to > max ? max : to;
}

/* A quiet word, a picture, what it shows. */
void cd_side(const dk_t *k, SDL_Rect q, const char *path, int waiting, const char *title, const char *sys, const char *text) {
    const theme_t *th = k->th;
    SDL_Rect b = {q.x + 36, q.y + 24, q.w - 72, 300};
    SDL_Texture *t = path && path[0] ? games_cover_get_file(k->r, path) : NULL;
    dk_tile(k, q);
    if (t) gd_fit(k, t, NULL, b, DK_PIC_R, th->surface);
    else {
        draw_rrect(k->r, b.x, b.y, b.w, b.h, 16, th->surface_2);
        if (!waiting && !(path && path[0])) dk_art(k, "frame", b.x + b.w / 2, b.y + b.h / 2, 6.4f);
    }
    int y = b.y + b.h + 24, x = q.x + 22, w = q.w - 44;
    y += dk_title(k, title, x, y, w, 36, 25, 3, th->text) + 12;
    if (sys && sys[0]) y += dk_text(k, sys, x, y, w, 19, 1, FONT_MEDIUM, th->muted) + 12;
    if (text && text[0]) dk_text(k, text, x, y, w, 21, 5, FONT_SEMIBOLD, th->muted);
}

/* ---- while a job runs or waits ---- */

static void count(const dk_t *k, int y, const char *n, const char *what) {
    gd_right(k, n, 616, y, ui_px(27), FONT_SEMIBOLD, k->th->text);
    gd_right(k, what, 616, y + ui_px(27) / 2 + ui_px(19) / 2 + 5, ui_px(19), FONT_MEDIUM, k->th->muted);
}

static void job(app_ctx_t *ctx, SDL_Renderer *r, const dk_t *k, int run) {
    const theme_t *th = k->th;
    const art_status_t *st = art_job_status();
    cov_panel_t p;
    char s[64], big[48], note[160];
    const char *name = NULL;
    int n = cov_rows(g_rows), pct = art_job_percent(), y0 = 76, sh = small();
    cov_panel(&p);
    if (pct < 0) pct = 0;
    dk_tile(k, (SDL_Rect){6, 70, 660, 628});
    dk_tile(k, (SDL_Rect){678, 70, 340, 628});
    snprintf(s, sizeof(s), "%d%%", pct);
    dots_text(r, s, 34, y0 + 18, 9.6f, th->text, DOTS_LEFT);
    int c = p.nf - 2;   /* the two counts come last */
    if (c >= 0) { count(k, y0 + 36, p.f[c].v, p.f[c].k); count(k, y0 + 36 + ui_px(27) + ui_px(19) + 18, p.f[c + 1].v, p.f[c + 1].k); }
    gd_dots(k, 26, 236, 20, 5, 0, 100, 31.4f, 0.72f, th->track);
    gd_dots(k, 26, 236, 20, 5, 0, pct, 31.4f, 0.76f, th->text);
    if (pct < 100) gd_dots(k, 26, 236, 20, 5, pct, pct + 1, 31.4f, 0.9f, run ? DOTS_LIVE : th->muted);
    if (g_cv.armed) { snprintf(big, sizeof(big), "Stop getting covers?"); snprintf(note, sizeof(note), "Press X again to stop. What is there stays."); }
    else if (run) {
        if (p.nf > 2) snprintf(big, sizeof(big), "%s left", p.f[0].v);
        else snprintf(big, sizeof(big), "%s", st->total > 0 ? p.lab : "Getting ready\xE2\x80\xA6");
        snprintf(note, sizeof(note), "You can leave or turn the screen off. It goes on.");
    } else { snprintf(big, sizeof(big), "%s", p.big); snprintf(note, sizeof(note), "%s", p.note); }
    int y = 412 + dk_text(k, big, 34, 412, 610, 27, 1, FONT_SEMIBOLD, th->text) + 6;
    dk_text(k, note, 34, y, 610, 20, 2, FONT_MEDIUM, th->muted);
    int vis = small_vis(), f = g_cv.scroll >= 0 ? g_cv.scroll : cov_now(g_rows, n) - vis + 2;
    if (f > n - vis) f = n - vis;
    g_first = f < 0 ? 0 : f;
    for (int i = 0; i < vis && g_first + i < n; ++i) {
        const cov_row_t *o = &g_rows[g_first + i];
        int cy = 548 + i * sh + sh / 2, px = ui_px(20), now = o->kind == CR_JOB && o->when == CW_NOW, next = o->kind == CR_JOB && o->when == CW_NEXT;
        dots_line(r, 34, 548 + i * sh, 606, th->track);
        if (now) gd_dots(k, 34, cy - 6, 1, 1, 0, 1, 12, 1, run ? DOTS_LIVE : th->muted);
        int x = 34 + (now ? 24 : 0), vw = font_measure(k->f, o->val, px, FONT_MEDIUM);
        gd_right(k, o->val, 640, cy, px, FONT_MEDIUM, th->muted);
        font_draw_ellipsis(k->f, r, o->label, x, kb_ty(cy, px), 640 - vw - 16 - x, px, FONT_SEMIBOLD, next ? th->muted : th->text);
    }
    if (!n) dk_text(k, "The games show up here one by one", 34, 566, 600, 20, 2, FONT_MEDIUM, th->muted);

    SDL_Texture *t = cov_newest(r, &name);
    dk_text(k, t ? "Just in" : run ? "Getting now" : "Waiting", 704, 92, 290, 20, 1, FONT_SEMIBOLD, th->muted);
    if (!t) { dk_art(k, "frame", 848, 260, 6.4f); return; }
    draw_rrect(r, 704, 132, 288, 288, 16, th->surface_2);
    SDL_RenderCopy(r, t, NULL, &(SDL_Rect){712, 140, 272, 272});
    dk_title(k, name, 704, 446, 290, 36, 25, 4, th->text);
    int con = art_sys_con(st->last_folder);
    if (con >= 0) dots_caps(r, games_lib_console(con)->tag, 704, 644, 4, th->text, DOTS_LEFT);
    (void)ctx;
}

/* ---- the systems ---- */

static void sums(const dk_t *k) {
    const theme_t *th = k->th;
    const int x = SIDE.x + 22, w = SIDE.w - 44;
    cov_panel_t p;
    float d = 9;
    cov_panel(&p);
    dk_tile(k, SIDE);
    int y = SIDE.y + 20 + dk_text(k, p.lab, x, SIDE.y + 20, w, 20, 1, FONT_SEMIBOLD, th->muted) + 14;
    while (d > 4 && dots_text_w(p.big, d) > w) d -= 0.2f;
    dots_text(k->r, p.big, x, y, d, th->text, DOTS_LEFT);
    y += (int)(10 * d) + 10;
    y += dk_text(k, p.sub, x, y, w, 20, 2, FONT_SEMIBOLD, th->muted) + 20;
    int lit = (int)(p.p * 100 + 0.5);
    if (lit == 100 && p.p < 1) lit = 99;
    gd_dots(k, x, y, 20, 5, lit, 100, 16.5f, 0.72f, th->track);
    gd_dots(k, x, y, 20, 5, 0, lit, 16.5f, 0.76f, th->text);
    y += 84 + 14 + ui_px(20) / 2 + 8;
    for (int i = 0; i < p.nf; ++i, y += ui_px(38)) dk_fact(k, x, y, w, p.f[i].k, p.f[i].v);
    if (p.note[0]) dk_text(k, p.note, x, y - ui_px(10), w, 20, 2, FONT_MEDIUM, th->muted);
}

static void systems(const dk_t *k) {
    int n = cov_rows(g_rows), step = rh() + 4;
    if (g_cv.cur >= n) g_cv.cur = n > 0 ? n - 1 : 0;
    sums(k);
    if (!n) { dk_text(k, "Nothing new", 30, 100, 580, 24, 1, FONT_SEMIBOLD, k->th->muted); return; }
    int vis = rows_first(&g_first, g_cv.cur, n);
    for (int i = g_first; i < n && i < g_first + vis; ++i) {
        const cov_row_t *o = &g_rows[i];
        SDL_Rect q = {LX, 74 + (i - g_first) * step, LW, rh()};
        int foc = i == g_cv.cur, cy = q.y + q.h / 2;
        dk_row_t w = {.label = o->label, .sub = o->sub, .value = o->val};
        if (o->kind == CR_LOOK) w.go = 1;
        else if (o->kind == CR_GAME) w.sub = NULL;
        else w.art_w = 82;
        dk_row(k, q, &w, foc, i == n - 1);
        if (!w.art_w) continue;
        gd_ink_t c = gd_ink(k, foc);
        if (o->kind == CR_GO) dots_pic(k->r, "save", q.x + 50, cy, 2.6f, c.ink, DOTS_CENTER);
        else if (o->con >= 0) {
            const char *tag = games_lib_console(o->con)->tag;
            float p = 3;
            while (p > 1.8f && dots_caps_w(tag, p) > 76) p -= 0.1f;
            dots_caps(k->r, tag, q.x + 50, cy - (int)(3.5f * p), p, c.ink, DOTS_CENTER);
        }
    }
}

/* ---- to fix ---- */

static void to_fix(const dk_t *k) {
    static int first;
    int n = art_data_count(), step = rh() + 4;
    if (g_cv.fix >= n) g_cv.fix = n - 1;
    int vis = rows_first(&first, g_cv.fix, n);
    char g[96], v[128], sys[48];
    for (int i = first; i < n && i < first + vis; ++i) {
        const char *a = art_data_guess(i);
        if (art_data_state(i) == AST_CHECK && a[0]) { art_clean_title(a, g, sizeof(g)); snprintf(v, sizeof(v), "Is it %s?", g); }
        else snprintf(v, sizeof(v), "No cover under this name");
        dk_row_t w = {.label = art_data_stem(i), .sub = v, .go = 1};
        dk_row(k, (SDL_Rect){LX, 74 + (i - first) * step, LW, rh()}, &w, i == g_cv.fix, i == n - 1);
    }
    int i = g_cv.fix, check = art_data_state(i) == AST_CHECK && art_data_guess(i)[0];
    art_sys_name(art_data_folder(i), sys, sizeof(sys));
    char title[160];
    art_clean_title(art_data_stem(i), title, sizeof(title));
    cd_side(k, SIDE, art_data_image(i), 0, title[0] ? title : art_data_stem(i), sys,
            ui_ab(check ? "A says yes, or looks for another one" : "A lets you search under another name"));
}

static void quiet(const dk_t *k, const char *art, const char *title, const char *body) { dk_empty(k, (SDL_Rect){6, 70, 1012, 628}, art, title, body); }

void cov_dots_body(app_ctx_t *ctx, SDL_Renderer *r) {
    dk_t k = gd_kit(ctx, r);
    cov_state_t cs = cov_state();
    char fix[32] = "To fix", c[24];
    int n = cs == CS_NONE ? 0 : cov_to_fix();
    gd_page(&k);
    if (cs == CS_NONE) {
        dk_empty(&k, (SDL_Rect){6, 6, 1012, 692}, "games", "No games yet", "Put games in the roms folder of your card. Their covers come from here.");
        return;
    }
    if (n > 0) { art_fmt_count(c, sizeof(c), n); snprintf(fix, sizeof(fix), "To fix %s", c); }
    dk_tabs(&k, (const char *const[]){"Covers", fix, "Options"}, CT_COUNT, g_cv.tab);
    if (g_cv.tab == CT_OPTS) cov_dots_opts(&k);
    else if (g_cv.tab == CT_FIX) {
        if (art_data_ready() < 0) art_data_load();
        if (art_data_ready() != 1) quiet(&k, "search", "One moment", "Looking at the card\xE2\x80\xA6");
        else if (!art_data_count()) quiet(&k, "frame", "Nothing to fix", "Games without a match show up here.");
        else to_fix(&k);
    } else if (cs == CS_LOADING) quiet(&k, "search", "One moment", "Looking at the card\xE2\x80\xA6");
    else if (cs == CS_RUN || cs == CS_HOLD) job(ctx, r, &k, cs == CS_RUN);
    else systems(&k);
}
