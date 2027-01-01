/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* The photo wall in the new look: three photos across, the chosen one bright and larger over its bar, a skyline of
 * how many there are in each month (or under each letter) above it and the same months at the right edge. A thumb is
 * made at the size of the chosen cell; the others show it without its rim, so nothing is scaled. */
#include "domains/photos/photos_dots.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/motion.h"
#include "core/types.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RIM 7   /* a cell that is not chosen is this much smaller on each side */

/* ---- months, letters ---- */

#define GROUPS 60
static struct { int n, cnt[GROUPS], end[GROUPS]; char name[GROUPS][8]; const char *names[GROUPS]; } G;

static void group_name(const ph_entry_t *e, char out[8]) {
    static const char *const mon[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    struct tm t;
    if (ph_sort_date) snprintf(out, 8, "%s", e->mtime > 0 && localtime_r(&e->mtime, &t) ? mon[t.tm_mon % 12] : "?");
    else snprintf(out, 8, "%c", isalpha((unsigned char)e->name[0]) ? toupper((unsigned char)e->name[0]) : '#');
}

/* Runs of photos of one month (one letter), in the order of the wall; worked out when the list changes. */
static void group(void) {
    static unsigned gen;
    static int by_date = -1;
    if (gen == ph_gen && by_date == ph_sort_date) return;
    gen = ph_gen; by_date = ph_sort_date;
    G.n = 0;
    for (int i = 0; i < ph_count && !ph_trash; ++i) {
        char s[8];
        if (ph_entries[i].is_dir) continue;
        group_name(&ph_entries[i], s);
        if ((G.n == 0 || strcmp(G.name[G.n - 1], s)) && G.n < GROUPS) {
            snprintf(G.name[G.n], sizeof(G.name[0]), "%s", s);
            G.names[G.n] = G.name[G.n];
            G.cnt[G.n++] = 0;
        }
        G.cnt[G.n - 1]++;
        G.end[G.n - 1] = i;
    }
}

static int group_at(int idx) {
    if (idx >= ph_count || ph_entries[idx].is_dir) return -1;
    for (int g = 0; g < G.n; ++g) if (idx <= G.end[g]) return g;
    return -1;
}

/* ---- the top: where we are, the chosen one, the skyline ---- */

static void head(const dk_t *k, const ph_entry_t *e) {
    const char *name = ph_pick && ph_at_root() ? "Choose a photo" : ph_folder_label();
    int plain = 1, x = 22, right = SCREEN_W - 24, np = ui_px(20), fp = ui_px(17);
    for (const char *p = name; *p; ++p) if ((unsigned char)*p > 126) plain = 0;
    if (plain && dots_text_w(name, 4) <= 380) { dots_text(k->r, name, x, 20, 4, k->th->text, DOTS_LEFT); x += dots_text_w(name, 4); }
    else {   /* a folder with a long name, or one with letters the dots do not have */
        int w = font_measure(k->f, name, 34, FONT_SEMIBOLD);
        if (w > 380) w = 380;
        font_draw_ellipsis(k->f, k->r, name, x, kb_ty(38, 34), w + 1, 34, FONT_SEMIBOLD, k->th->text);
        x += w;
    }
    x += 30;
    if (G.n > 1) {
        int max = 1;
        float p = 360.0f / (float)G.n;
        if (p > 12) p = 12;
        for (int i = 0; i < G.n; ++i) if (G.cnt[i] > max) max = G.cnt[i];
        right = 968 - (int)(p * (float)G.n);
        dk_sky(k, right, 68 - (int)(5 * p), G.cnt, G.n, max, 5, p, group_at(ph_sel));
        right -= 24;
    }
    char facts[96];
    int days = ph_trash ? pht_days(ph_sel) : -1;
    if (days > 0) snprintf(facts, sizeof(facts), "Goes in %d day%s", days, days == 1 ? "" : "s");
    else if (ph_trash) snprintf(facts, sizeof(facts), "%s", days ? "" : "Goes soon");
    else if (e->is_dir) ph_album_facts(e, facts, sizeof(facts));
    else ph_photo_facts(e, facts, sizeof(facts));
    int one = !facts[0];
    font_draw_ellipsis(k->f, k->r, e->name, x, kb_ty(one ? 40 : 26, np), right - x, np, FONT_SEMIBOLD, k->th->text);
    if (!one) font_draw_ellipsis(k->f, k->r, facts, x, kb_ty(54, fp), right - x, fp, FONT_MEDIUM, k->th->muted);
}

/* ---- cells ---- */

static void dim(const dk_t *k, SDL_Rect q) {
    SDL_Color c = k->th->bg;
    SDL_SetRenderDrawBlendMode(k->r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(k->r, c.r, c.g, c.b, ui_light() ? 51 : 90);
    SDL_RenderFillRect(k->r, &q);
    SDL_SetRenderDrawBlendMode(k->r, SDL_BLENDMODE_NONE);
}

/* The part of thumb t that lies in cell c, drawn into q (inside c), 1:1. */
static void picture(const dk_t *k, SDL_Texture *t, SDL_Rect c, SDL_Rect q) {
    SDL_Rect from = {q.x - c.x, q.y - c.y, q.w, q.h};
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
    SDL_RenderCopy(k->r, t, &from, &q);
}

/* An album: its first picture, its name under it. */
static void album(const dk_t *k, const ph_entry_t *e, SDL_Texture *t, SDL_Rect c, SDL_Rect q, int foc, int quiet) {
    int np = ui_px(20), band = np + 32, cy = q.y + q.h - band / 2;
    const char *pic = e->special ? "pict" : "folder";
    SDL_Color bg = foc ? k->th->inv_fill : k->th->surface, fg = foc ? k->th->inv_fg : k->th->text, mu = foc ? k->th->inv_muted : k->th->muted;
    SDL_Rect p = {q.x, q.y, q.w, q.h - band};
    if (t) {
        picture(k, t, c, p);
        if (quiet) dim(k, p);
        draw_rect(k->r, q.x, q.y + q.h - band, q.w, band, bg);
    } else {
        draw_rect(k->r, q.x, q.y, q.w, q.h, bg);
        dots_pic(k->r, pic, p.x + p.w / 2, p.y + p.h / 2 + 10, 5, mu, DOTS_CENTER);
    }
    dots_pic(k->r, pic, q.x + 32, cy, 2, mu, DOTS_CENTER);
    font_draw_ellipsis(k->f, k->r, e->name, q.x + 60, kb_ty(cy, np), q.w - 74, np, FONT_SEMIBOLD, fg);
}

static void cell(const dk_t *k, const ph_geo_t *g, int i, int x, int y, int foc) {
    const ph_entry_t *e = &ph_entries[i];
    int m = foc ? 0 : RIM, quiet = !foc && !kb_focus_suppressed();
    SDL_Rect c = {x, y, g->cw, g->ch}, q = {x + m, y + m, g->cw - 2 * m, g->ch - 2 * m};
    SDL_Texture *t = e->bad ? NULL : ph_thumb_get(i);
    if (e->is_dir) album(k, e, t, c, q, foc, quiet);
    else if (t) { picture(k, t, c, q); if (quiet) dim(k, q); }
    else {
        draw_rect(k->r, q.x, q.y, q.w, q.h, k->th->surface);
        if (e->bad) {
            int np = ui_px(18), nw = font_measure(k->f, e->name, np, FONT_MEDIUM), mw = q.w - 36;
            if (nw > mw) nw = mw;
            dots_pic(k->r, "pict", q.x + q.w / 2, q.y + q.h / 2 - 22, 3.4f, k->th->muted, DOTS_CENTER);
            font_draw_ellipsis(k->f, k->r, e->name, q.x + (q.w - nw) / 2, kb_ty(q.y + q.h / 2 + 40, np), nw + 1, np, FONT_MEDIUM, k->th->muted);
        }
    }
    dots_round(k->r, q, g->rad, k->th->bg);
    if (foc) dk_bar(k, x, y + g->ch + 2, g->cw);
}

static void empty(const dk_t *k) {
    SDL_Rect q = {6, 6, 1012, 692};
    if (ph_trash) dk_empty(k, q, "trash", "The trash is empty", "Photos you delete stay here for 30 days before they are gone for good.");
    else if (ph_pick) dk_empty(k, q, "photos", "No photos to choose from", "Copy pictures (JPEG, PNG, BMP, GIF) to the photos folder on SD1, then come back.");
    else if (ph_at_root()) dk_empty(k, q, "photos", "No photos yet", "Copy pictures (JPEG, PNG, BMP, GIF) to the photos folder on SD1. Every folder becomes an album.");
    else dk_empty(k, q, "photos", "This album is empty", "This folder has no pictures PocketOS can show.");
}

void phd_wall(app_ctx_t *ctx, SDL_Renderer *r) {
    dk_t k = {r, app_font(ctx), app_theme(ctx)};
    if (ph_count == 0) { empty(&k); return; }
    ph_geo_t g = ph_geo();
    int cols = g.cols, px = g.cw + g.gx, pitch = g.ch + g.gy, row = ph_sel / cols;
    if (row < ph_top_row) ph_top_row = row;
    if (row >= ph_top_row + g.rows) ph_top_row = row - g.rows + 1;
    if (ph_sheet) kb_focus_suppress(1);
    group();
    head(&k, &ph_entries[ph_sel]);
    static motion_t mo;
    static unsigned gen;
    int to = ph_top_row * pitch;
    if (gen != ph_gen || abs(to - (int)mo.to) > pitch) { gen = ph_gen; motion_set(&mo, (float)to); }   /* another list, or a jump: at once */
    int scr = motion_follow(&mo, to, MO_SCROLL);
    SDL_Rect clip = {0, 72, SCREEN_W, DK_BOT - 72};
    SDL_RenderSetClipRect(r, &clip);
    for (int i = scr / pitch * cols; i < ph_count && (i / cols) * pitch - scr < DK_BOT; ++i)
        if (i != ph_sel || kb_focus_suppressed()) cell(&k, &g, i, g.x + (i % cols) * px, g.y + (i / cols) * pitch - scr, 0);
    if (!kb_focus_suppressed()) cell(&k, &g, ph_sel, g.x + (ph_sel % cols) * px, g.y + row * pitch - scr, 1);   /* last, over its neighbours */
    SDL_RenderSetClipRect(r, NULL);
    dk_rail(&k, G.names, G.n, group_at(ph_sel), 82, 694);
    if (ph_sheet) { kb_focus_suppress(0); phd_wall_menu(ctx, r); }
}
