/* SPDX-License-Identifier: AGPL-3.0-only */
/* Search in the new look: what is typed large, how many were found as a number in dots, what was found by kind beside the list. */
#include "domains/search/search_priv.h"
#include "domains/search/search_job.h"
#include "core/dkit.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/osk.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

#define LIST_Y 200
#define LIST_W 690
#define ROW_H  ui_px(74)

static const char *const NAME[SS_TABS] = {"All", "Games", "Music", "Videos", "Books", "Photos", "Files", "Settings"};
static const char *const PIC[SK_COUNT] = {"pad", "note", "tv", "book", "hill", "folder", "knobs"};

int ss_dots_page_rows(void) { return ui_rows_fit(DK_BOT - 6 - LIST_Y, ROW_H, 3); }

static void query(const dk_t *k, int typing) {
    const theme_t *th = k->th;
    const int cy = 128, room = 620;
    dk_tile(k, (SDL_Rect){6, 70, 692, 116});
    dk_tile(k, (SDL_Rect){710, 70, 308, 116});
    int px = 46, x = 38;
    const char *q = ss_query;
    if (q[0]) {
        while (px > 28 && font_measure(k->f, q, px, FONT_SEMIBOLD) > room) px -= 2;
        while (*q && font_measure(k->f, q, px, FONT_SEMIBOLD) > room) do ++q; while ((*q & 0xC0) == 0x80);   /* the end stays in sight */
        font_draw(k->f, k->r, q, x, kb_ty(cy, px), px, FONT_SEMIBOLD, th->text);
        x += font_measure(k->f, q, px, FONT_SEMIBOLD) + 5;
    } else font_draw(k->f, k->r, typing ? "Type a name" : "Search", x + 12, kb_ty(cy, 36), 36, FONT_SEMIBOLD, th->muted);
    if (typing) draw_rrect(k->r, x, cy - 24, 5, 48, 2, DOTS_LIVE);
    if (!q[0] || !ss_shown[0]) { dots_pic(k->r, "find", 864, cy, 7, th->track, DOTS_CENTER); return; }
    char n[16];
    int t = ss_total(), lp = ui_px(20);
    snprintf(n, sizeof(n), "%d", t);
    dots_text(k->r, n, 998, 97, 7, t ? th->text : th->muted, DOTS_RIGHT);
    font_draw_ellipsis(k->f, k->r, sj_indexing() ? "Looking\xE2\x80\xA6" : "Found", 728, kb_ty(cy, lp), 998 - 728 - dots_text_w(n, 7) - 12, lp, FONT_MEDIUM, th->muted);
}

/* What it looks through, before a letter is typed. */
static void kinds(const dk_t *k) {
    for (int i = 0; i < SK_COUNT; ++i) {
        SDL_Rect q = {6 + i * 145, 198, i == SK_COUNT - 1 ? 142 : 139, 238};
        int px = ui_px(19);
        dk_tile(k, q);
        dots_pic(k->r, PIC[i], q.x + q.w / 2, 292, 5, k->th->muted, DOTS_CENTER);
        while (px > 16 && font_measure(k->f, NAME[i + 1], px, FONT_SEMIBOLD) > q.w - 12) --px;
        font_draw_center(k->f, k->r, NAME[i + 1], q.x + q.w / 2, kb_ty(396, px), px, FONT_SEMIBOLD, k->th->muted);
    }
}

static void nothing(const dk_t *k) {
    dk_tile(k, (SDL_Rect){6, 198, 1012, 238});
    dots_text(k->r, sj_indexing() ? "Looking\xE2\x80\xA6" : "Nothing found", 40, 254, 5.4f, k->th->text, DOTS_LEFT);
    dk_text(k, sj_indexing() ? "The list of what is on the cards is being made" : "Try fewer letters, or another word", 42, 336, 480, 22, 2, FONT_MEDIUM, k->th->muted);
    dk_art(k, "search", 800, 317, 8.6f);
}

static void hit(const dk_t *k, SDL_Rect q, const si_hit_t *h, int wide, int foc, int last) {
    char sub[sizeof(h->sub) + 4];   /* "roms, gba": one kind of divider on the page */
    size_t o = 0;
    for (const char *p = h->sub; *p && o + 3 < sizeof(sub); ++p) {
        if (!strncmp(p, " \xC2\xB7 ", 4)) { sub[o++] = ','; sub[o++] = ' '; p += 3; }
        else sub[o++] = *p;
    }
    sub[o] = '\0';
    dk_row(k, q, &(dk_row_t){.label = h->name, .value = wide ? sub : NULL, .sub = wide ? NULL : sub, .pic = PIC[h->kind]}, foc, last);
}

/* While typing: the first four, best of each kind first. */
static void preview(const dk_t *k) {
    static ss_row_t rows[SS_MAX_ROWS];
    int n = ss_rows(rows), at = 0;
    if (!n) { nothing(k); return; }
    for (int i = 0; i < n && at < 4; ++i) {
        if (rows[i].type != ROW_HIT) continue;
        hit(k, (SDL_Rect){12, 196 + at * 62, 1000, 60}, &ss_top[rows[i].kind].hits[rows[i].idx], 1, 0, at == 3);
        ++at;
    }
}

/* How many of each kind. */
static void counts(const dk_t *k) {
    const theme_t *th = k->th;
    int max = 1, px = ui_px(19), step = 500 / SK_COUNT;
    dk_tile(k, (SDL_Rect){710, 198, 308, 500});
    for (int i = 0; i < SK_COUNT; ++i) if (ss_top[i].total > max) max = ss_top[i].total;
    for (int i = 0; i < SK_COUNT; ++i) {
        int n = ss_top[i].total, y = 198 + i * step + step / 2 - 12, on = ss_tab == 0 || ss_tab == i + 1;
        SDL_Color c = n && on ? th->text : th->muted;
        char s[16];
        snprintf(s, sizeof(s), "%d", n);
        dots_pic(k->r, PIC[i], 752, y + 11, 3, n ? c : th->control, DOTS_CENTER);
        int w = font_draw_right(k->f, k->r, s, 998, kb_ty(y, px), px, FONT_MONO, c);
        font_draw_ellipsis(k->f, k->r, NAME[i + 1], 800, kb_ty(y, px), 190 - w, px, FONT_SEMIBOLD, c);
        dk_track(k, 797, y + px, 14, 1, 14.4f, n ? (double)n / max : 0, 0);
    }
}

static void results(const dk_t *k) {
    static ss_row_t rows[SS_MAX_ROWS];
    int n = ss_rows(rows), vis = ss_page_rows(), h = ROW_H;
    ss_clamp(rows, n);
    counts(k);
    if (!n) {
        char t[48];
        snprintf(t, sizeof(t), ss_tab ? "No %s" : "Nothing found", ss_tab ? NAME[ss_tab] : "");
        if (ss_tab) t[3] = (char)(t[3] | 32);
        dk_empty(k, (SDL_Rect){6, 198, 692, 500}, "search", t, ss_tab ? "Nothing of this kind has that name. Look in All, or change the word." : "Try fewer letters, or another word.");
        return;
    }
    for (int i = 0; i < vis && ss_scroll + i < n; ++i) {
        const ss_row_t *w = &rows[ss_scroll + i];
        SDL_Rect q = {12, LIST_Y + i * (h + 3), LIST_W, h};
        int foc = ss_scroll + i == ss_sel, last = i == vis - 1 || ss_scroll + i == n - 1;
        if (w->type == ROW_HIT) { hit(k, q, &ss_top[w->kind].hits[w->idx], 0, foc, last); continue; }
        char t[48], v[16];
        snprintf(t, sizeof(t), "All %s", NAME[w->kind + 1]);
        for (char *p = t + 4; *p; ++p) if (*p >= 'A' && *p <= 'Z') *p = (char)(*p + 32);
        snprintf(v, sizeof(v), "%d", ss_top[w->kind].total);
        dk_row(k, q, &(dk_row_t){.label = t, .value = v, .pic = "list", .go = 1}, foc, last);
    }
}

/* Before a word: the searches made last. */
static void before(const dk_t *k) {
    int n = ss_recent_count(), h = ui_px(62);
    if (!n) { dk_empty(k, (SDL_Rect){6, 6, 1012, 692}, "search", "Search", "Games, music, videos, books, photos, files and settings, all at once."); return; }
    dk_head(k, "Search", NULL);
    query(k, 0);
    for (int i = 0; i < n; ++i)
        dk_row(k, (SDL_Rect){12, LIST_Y + i * (h + 3), 1000, h}, &(dk_row_t){.label = ss_recent_q[i], .value = "Searched before", .pic = "find"}, i == ss_sel, i == n - 1);
}

void search_dots_render(app_ctx_t *ctx, SDL_Renderer *r) {
    dk_t k = {r, app_font(ctx), app_theme(ctx)};
    if (ss_osk_open) {
        dk_head(&k, "Search", NULL);
        query(&k, 1);
        if (!ss_query[0]) kinds(&k);
        else if (ss_shown[0]) preview(&k);
        osk_draw_keys(ctx, r);
        return;
    }
    if (ss_opts_open) kb_focus_suppress(1);
    if (!ss_query[0]) before(&k);
    else {
        dk_tabs(&k, NAME, SS_TABS, ss_tab);
        query(&k, 0);
        results(&k);
    }
    if (!ss_opts_open) return;
    kb_focus_suppress(0);
    const char *name;
    int sel = ss_opts_sel(&name);
    dk_menu(&k, name, (const dk_row_t[]){{.label = "Open", .pic = "play"}, {.label = "Show in Files", .pic = "folder", .go = 1}}, 2, sel);
}
