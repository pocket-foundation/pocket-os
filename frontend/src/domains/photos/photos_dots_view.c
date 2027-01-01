/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* What lies over a photo in the new look: its line (name, day, size, zoom) with the keys under it, small tiles for the
 * slideshow, the zoom and the place among the others, and the Y menus of the wall, the photo and the trash. */
#include "domains/photos/photos_dots.h"
#include "core/fsx.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/types.h"

#include <stdio.h>
#include <string.h>

#define ZOOMS 5   /* steps of the viewer, whole picture first */

void phd_hints(app_ctx_t *ctx, SDL_Renderer *r, const char *hints, const char *meta) {
    const theme_t *th = app_theme(ctx);
    int px = ui_m()->hint_meta_px, max_x = SCREEN_W - 32;
    draw_rect(r, 0, DK_BOT, SCREEN_W, SCREEN_H - DK_BOT, th->bg);
    if (meta && meta[0]) max_x -= font_draw_tnum_right(app_font(ctx), r, meta, SCREEN_W - 32, kb_ty(SCREEN_H - HINTBAR_H / 2, px), px, FONT_MEDIUM, th->muted) + 22;
    shell_draw_hints(ctx, r, 16, HINTS_Y, max_x, hints);
}

/* "11 of 218" among the photos, folders not counted. */
static void where(char *out, size_t cap) {
    int n = 0, at = 0;
    for (int i = 0; i < ph_count; ++i) if (!ph_entries[i].is_dir) { ++n; if (i == phv_idx) at = n; }
    snprintf(out, cap, "%d of %d", at, n);
}

/* al as in dots_text(): x is the left edge, the middle or the right edge. */
static void note(const dk_t *k, const char *s, int x, int al, int live) {
    int px = ui_px(20), h = px + 26, w = font_measure_tnum(k->f, s, px, FONT_SEMIBOLD) + 36 + (live ? 24 : 0);
    x = al == DOTS_CENTER ? x - w / 2 : al == DOTS_RIGHT ? x - w : x;
    draw_rrect(k->r, x, 16, w, h, 16, k->th->surface);
    if (live) draw_disc(k->r, x + 25, 16 + h / 2, 12, DOTS_LIVE);
    font_draw_tnum(k->f, k->r, s, x + 18 + (live ? 24 : 0), kb_ty(16 + h / 2, px), px, FONT_SEMIBOLD, k->th->text);
}

static void when(const ph_entry_t *e, int have, char *out, size_t cap) {
    static const char *const mon[12] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    int y, m, d;
    struct tm t;
    out[0] = '\0';
    if (have && sscanf(phv_cur.taken, "%4d:%2d:%2d", &y, &m, &d) == 3 && m >= 1 && m <= 12)
        snprintf(out, cap, "Taken %d %s %d, %.5s", d, mon[m - 1], y, strlen(phv_cur.taken) > 15 ? phv_cur.taken + 11 : "");
    else if (e->mtime > 0 && localtime_r(&e->mtime, &t))
        snprintf(out, cap, "Changed %d %s %d, %02d:%02d", t.tm_mday, mon[t.tm_mon % 12], t.tm_year + 1900, t.tm_hour, t.tm_min);
}

static void line(const dk_t *k) {
    const ph_entry_t *e = &ph_entries[phv_idx];
    int have = phv_cur.idx == phv_idx && phv_cur.gen == ph_gen, np = ui_px(26), sp = ui_px(19), y1 = 626, y2 = 664, w;
    char s[160], day[64], size[24];
    draw_rrect(k->r, 16, 590, 992, 104, 22, k->th->surface);
    s[0] = '\0';
    if (have && phv_cur.ow > 0) snprintf(s, sizeof(s), "%d \xC3\x97 %d", phv_cur.ow, phv_cur.oh);
    w = s[0] ? font_draw_right(k->f, k->r, s, 984, kb_ty(y1, sp), sp, FONT_MONO, k->th->muted) : 0;
    font_draw_ellipsis(k->f, k->r, e->name, 40, kb_ty(y1, np), 944 - w - 28, np, FONT_SEMIBOLD, k->th->text);
    int zp = phv_zoom_pct();
    if (!phv_zoom) snprintf(s, sizeof(s), "%s", zp > 0 ? "Whole picture" : "");
    else snprintf(s, sizeof(s), "%d%%", zp);
    w = font_draw_right(k->f, k->r, s, 984, kb_ty(y2, sp), sp, phv_zoom ? FONT_MONO : FONT_MEDIUM, k->th->muted);
    if (phv_zoom) { dots_field(k->r, 984 - w - 14 - 80, y2 - 8, ZOOMS, 1, phv_zoom + 1, 16, 0.76f, k->th->text, k->th->track); w += 94; }
    str_size(size, sizeof(size), (long long)e->size);
    when(e, have, day, sizeof(day));
    int n = snprintf(s, sizeof(s), "%s%s%s", day, day[0] ? ", " : "", size);
    if (phv_rot && n > 0 && n < (int)sizeof(s)) snprintf(s + n, sizeof(s) - (size_t)n, ", turned %d\xC2\xB0", phv_rot * 90);
    font_draw_ellipsis(k->f, k->r, s, 40, kb_ty(y2, sp), 944 - w - 28, sp, FONT_MEDIUM, k->th->muted);
}

void phd_cant(app_ctx_t *ctx, SDL_Renderer *r, const char *title, const char *why) {
    dk_empty(&(dk_t){r, app_font(ctx), app_theme(ctx)}, (SDL_Rect){6, 6, 1012, 692}, "photos", title, why);
}

void phd_view(app_ctx_t *ctx, SDL_Renderer *r) {
    dk_t k = {r, app_font(ctx), app_theme(ctx)};
    Uint32 now = SDL_GetTicks();
    int failed = phv_cur.idx == phv_idx && phv_cur.gen == ph_gen && phv_cur.err;
    int bar = failed || phv_info || (phv_hint_until && !SDL_TICKS_PASSED(now, phv_hint_until));
    char s[48];
    if (phv_sheet) { phd_view_menu(ctx, r); return; }
    if (phv_slide) { snprintf(s, sizeof(s), "Slideshow, %d s", ph_slide_s); note(&k, s, 16, DOTS_LEFT, 1); }
    if (phv_zoom > 0 && !phv_info) { snprintf(s, sizeof(s), "%d%%", phv_zoom_pct()); note(&k, s, SCREEN_W - 16, DOTS_RIGHT, 0); }
    where(s, sizeof(s));
    if (!bar) {
        if (phv_pos_until && !SDL_TICKS_PASSED(now, phv_pos_until)) note(&k, s, SCREEN_W / 2, DOTS_CENTER, 0);
        return;
    }
    if (phv_info) line(&k);
    phd_hints(ctx, r, failed ? "[Left/Right] Photo  [Y] Options  [B] Back" : "[Left/Right] Photo  [Up/Down] Zoom  [X] Turn  [A] Info  [Y] Options  [B] Back", s);
}

/* ---- the Y menus: the keys of the classic sheets, one under the other ---- */

static const char *title_of(int idx) { return idx >= 0 && idx < ph_count ? ph_entries[idx].name : "Photos"; }

void phd_wall_menu(app_ctx_t *ctx, SDL_Renderer *r) {
    if (ph_trash) { pht_sheet(ctx, r, ph_sel, 4, ph_sheet_sel, 0); return; }
    dk_t k = {r, app_font(ctx), app_theme(ctx)};
    char iv[24], tn[24];
    snprintf(iv, sizeof(iv), "%d s", ph_slide_s);
    snprintf(tn, sizeof(tn), pht_n > 0 ? "%d" : "Empty", pht_n);
    const dk_row_t row[6] = {
        {.label = "Sort by name", .pic = "text", .value = ph_sort_date ? "" : "On"}, {.label = "Sort by date", .pic = "glass", .value = ph_sort_date ? "On" : ""},
        {.label = "Start slideshow", .pic = "play"}, {.label = "Each photo stays", .pic = "repeat", .value = iv},
        {.label = "Move to trash", .pic = "box", .off = !pht_can_delete(ph_sel)}, {.label = "Open trash", .pic = "back", .value = tn, .go = 1}};
    dk_menu(&k, ph_pick ? "Photos" : title_of(ph_sel), row, ph_wall_keys(), ph_sheet_sel);
}

void phd_view_menu(app_ctx_t *ctx, SDL_Renderer *r) {
    if (ph_trash) { pht_sheet(ctx, r, phv_idx, 2, phv_sheet_sel, 1); return; }
    dk_t k = {r, app_font(ctx), app_theme(ctx)};
    char iv[24];
    int ok = phv_wall_ok();
    snprintf(iv, sizeof(iv), "%d s", ph_slide_s);
    const dk_row_t row[5] = {
        {.label = "Start slideshow", .pic = "play"}, {.label = "Each photo stays", .pic = "repeat", .value = iv},
        {.label = phv_info ? "Hide info" : "Show info", .pic = "text"},
        {.label = "Lock wallpaper", .pic = "lock", .off = !ok, .sub = ok ? NULL : "It is on a server: copy it to the card first", .go = ok},
        {.label = "Move to trash", .pic = "box"}};
    dk_menu(&k, title_of(phv_idx), row, ph_remote ? 4 : 5, phv_sheet_sel);
    phd_hints(ctx, r, "[A] Choose  [B] Close", NULL);
}

void phd_trash_menu(app_ctx_t *ctx, SDL_Renderer *r, int idx, int nk, int sel, int full) {
    dk_t k = {r, app_font(ctx), app_theme(ctx)};
    char n[24];
    snprintf(n, sizeof(n), "%d", pht_n);
    const dk_row_t row[4] = {{.label = "Put back", .pic = "back"}, {.label = "Delete for good", .pic = "box", .danger = 1},
                             {.label = "Put all back", .pic = "back", .value = n}, {.label = "Empty trash", .pic = "box", .value = n, .danger = 1}};
    if (!pht_ask) dk_menu(&k, title_of(idx), row, nk, sel);
    if (full) phd_hints(ctx, r, pht_ask ? "[Left/Right] Choose  [A] OK  [B] Cancel" : "[A] Choose  [B] Close", NULL);
}
