/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Files overlay panels: the file ops key grid, file / folder info (folder
 * size is calculated on a worker: "calculating…"), and the unsupported-file
 * sheet. Transfer panels are in files_xfer_ui.c, the name keyboard in
 * files_name.c. */
#include "domains/files/files_priv.h"
#include "domains/files/files_xfer.h"
#include "core/kb.h"
#include "core/sprite.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

pm_t fs_pm(void) {
    const ui_metrics_t *m = ui_m();
    if (!m->console) return (pm_t){0, 760, 24, 20, 18, 16, 60, 28, 56};
    return (pm_t){1, 880, m->heading_px, m->primary_px - 4, m->secondary_px, m->meta_px, m->key_h, 32, ui_px(64)};
}

void fs_ask_sheet(app_ctx_t *ctx, SDL_Renderer *r, const char *title, const char *sub, const kb_btn_t keys[2], int sel) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    pm_t P = fs_pm();
    int kh = P.kh, pw = P.c ? 820 : 680, ph = P.c ? 196 + kh : 220, px = ui_centre_x(pw), py = P.c ? (KB_CONTENT_H + TOPBAR_H - ph) / 2 : 230;
    int x = px + P.pad, iw = pw - 2 * P.pad;
    kb_panel(r, th, px, py, pw, ph);
    font_draw_ellipsis(f, r, title, x, kb_ty(P.c ? py + 48 : py + 42, P.t), iw, P.t, FONT_SEMIBOLD, th->text);
    font_draw_ellipsis(f, r, sub, x, kb_ty(P.c ? py + 100 : py + 94, P.s), iw, P.s, FONT_MEDIUM, th->muted);
    kb_buttons_fill(r, f, th, x, py + ph - P.pad - kh, iw, kh, P.p, keys, 2, sel);
}

static void render_ops(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    pm_t P = fs_pm();
    int n = fs_ops_count(), rows = (n + 1) / 2;
    int kh = P.kh, kg = P.c ? 16 : 16, hdr = P.c ? 96 : 84;
    if (P.c) {   /* keep the panel between the bands at large text sizes */
        int room = KB_CONTENT_H - TOPBAR_H - 16 - hdr - 28;
        if (rows * (kh + kg) > room) kh = room / rows - kg;
    }
    int px = (SCREEN_W - P.pw) / 2, pw = P.pw, ph = P.c ? hdr + rows * (kh + kg) + 12 : 96 + rows * 76;
    int py = P.c ? TOPBAR_H + (KB_CONTENT_H - TOPBAR_H - ph) / 2 : (KB_CONTENT_H - ph) / 2;
    kb_panel(r, th, px, py, pw, ph);
    char hdr_s[300]; int sc = fs_sel_count();
    int hy = P.c ? py + 48 : py + 40;
    font_draw(f, r, "File ops", px + P.pad, kb_ty(hy, P.t), P.t, FONT_SEMIBOLD, th->text);
    if (sc > 0) snprintf(hdr_s, sizeof(hdr_s), "%d selected", sc);
    else snprintf(hdr_s, sizeof(hdr_s), "%s", fs_count > 0 ? fs_entries[fs_sel].name : "(empty)");
    int hx = P.c ? px + P.pad + font_measure(f, "File ops", P.t, FONT_SEMIBOLD) + 20 : px + 160;
    font_draw_ellipsis(f, r, hdr_s, hx, kb_ty(hy, P.s), px + pw - P.pad - hx, P.s, P.c ? FONT_MEDIUM : FONT_REGULAR, th->muted);
    int playing = fs_sel_has_playing();
    for (int i = 0; i < n; ++i) {
        int id = fs_ops_id(i), kw = (pw - 2 * P.pad - 28) / 2, bx = px + P.pad + (i % 2) * (kw + 28);
        int by = P.c ? py + hdr + (i / 2) * (kh + kg) : py + 84 + (i / 2) * 76, kc = by + kh / 2;
        int dim = fs_ops_dim(id), foc = (fs_ops_sel == i);
        kb_key_style_t st = dim ? KEY_MOD : (id == OP_DELETE) ? KEY_DNG : (id == OP_PASTE) ? KEY_PRI : KEY_ALPHA;
        SDL_Color lg = kb_key(r, th, bx, by, kw, kh, st, foc);
        if (dim) lg = kb_key_muted(th, foc);
        const char *lbl = fs_ops_label(id);
        int isz = P.c ? 32 : 24, ig = P.c ? 44 : 34;
        int ic = (id == OP_DELETE) ? ICON_TRASH : -1, tw = font_measure(f, lbl, P.p, FONT_SEMIBOLD);
        int lx = bx + (kw - tw - (ic >= 0 ? ig : 0)) / 2;
        if (ic >= 0) { sprite_icon(r, ic, isz, lx + isz / 2, kc, lg); lx += ig; }
        font_draw(f, r, lbl, lx, kb_ty(kc, P.p), P.p, FONT_SEMIBOLD, lg);
        if (dim && playing && (id == OP_MOVE || id == OP_DELETE || id == OP_RENAME))
            font_draw_right(f, r, "Playing", bx + kw - 16, kb_ty(kc, P.mt), P.mt, FONT_MEDIUM, kb_key_muted(th, foc));
    }
}

static void render_info(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    if (fs_count <= 0) return;
    pm_t P = fs_pm();
    int pw = P.pw, px = (SCREEN_W - pw) / 2, py = P.c ? 110 : 130, ph = P.c ? 108 + 5 * P.lh + 16 : 400;
    if (P.c && py + ph > KB_CONTENT_H - 12) py = KB_CONTENT_H - 12 - ph;
    int hy = P.c ? py + 48 : py + 40, x = px + P.pad;
    kb_panel(r, th, px, py, pw, ph);
    int sc = fs_sel_count();
    if (sc > 0) {   /* marked items: count + the size of the marked files (folders not walked) */
        long long b = 0; int dirs = 0;
        for (int i = 0; i < fs_count; ++i) if (fs_entries[i].selected) { fs_entry_ensure(i); if (fs_entries[i].is_dir) dirs++; else b += fs_entries[i].size; }
        char t[64], sz[32], l[96];
        snprintf(t, sizeof(t), "%d selected", sc);
        font_draw(f, r, t, x, kb_ty(hy, P.t), P.t, FONT_SEMIBOLD, th->text);
        fs_fsize(sz, sizeof(sz), (off_t)b, 0);
        snprintf(l, sizeof(l), "%d file%s \xC2\xB7 %s", sc - dirs, sc - dirs == 1 ? "" : "s", sz);
        font_draw_tnum(f, r, l, x, kb_ty(P.c ? py + 120 : py + 98, P.p), P.p, FONT_SEMIBOLD, th->text);
        if (dirs) { snprintf(l, sizeof(l), "%d folder%s (open info on a folder for its size)", dirs, dirs == 1 ? "" : "s");
                    font_draw_ellipsis(f, r, l, x, kb_ty(P.c ? py + 166 : py + 136, P.s), pw - 2 * P.pad, P.s, FONT_MEDIUM, th->muted); }
        return;
    }
    fs_entry_ensure(fs_sel);
    const f_entry_t *e = &fs_entries[fs_sel];
    font_draw(f, r, e->is_dir ? "Folder info" : "File info", x, kb_ty(hy, P.t), P.t, FONT_SEMIBOLD, th->text);
    char sz[48], ts[64], kv[96], tag[16];
    fs_fsize(sz, sizeof(sz), e->size, e->is_dir);
    if (e->is_dir) {
        long long b = 0; int nf = 0, nd = 0, st = xf_size_get(&b, &nf, &nd);
        char bs[24]; fs_fsize(bs, sizeof(bs), (off_t)b, 0);
        if (st == 1) snprintf(sz, sizeof(sz), "Calculating\xE2\x80\xA6 %s", bs);
        else if (st == 2) snprintf(sz, sizeof(sz), "%s \xC2\xB7 %d files \xC2\xB7 %d folders", bs, nf, nd);
        else snprintf(sz, sizeof(sz), "Folder");
    }
    struct tm *tmv = localtime(&e->mtime);
    snprintf(ts, sizeof(ts), "%04d-%02d-%02d %02d:%02d", tmv ? (tmv->tm_year + 1900) % 10000 : 2026,
             tmv ? (tmv->tm_mon + 1) % 100 : 1, tmv ? tmv->tm_mday % 100 : 1, tmv ? tmv->tm_hour % 100 : 0, tmv ? tmv->tm_min % 100 : 0);
    kb_copy(tag, sizeof(tag), fs_ktag(e));
    if (e->is_dir) snprintf(kv, sizeof(kv), "%s", sz); else snprintf(kv, sizeof(kv), "%s  \xC2\xB7  %s", tag, sz);
    const char *k[5] = {"Name", e->is_dir ? "Size" : "Kind / size", "Access", "Modified", "Folder"};
    char where[MAX_P]; fs_card_path(where, sizeof(where), fs_cwd);
    const char *v[5] = {e->name, kv, e->writable ? "Read & write" : "Read only", ts, where};
    int vx = P.c ? x + ui_px(190) : px + 190;
    for (int i = 0; i < 5; ++i) {
        int ry = P.c ? py + 104 + i * P.lh : py + 84 + i * 56, cy = P.c ? ry + P.lh / 2 : ry + 14;
        if (P.c) draw_rrect(r, x - 8, ry + 4, pw - 2 * P.pad + 16, P.lh - 8, 16, th->surface);
        font_draw(f, r, k[i], P.c ? x + 12 : x, kb_ty(cy, P.mt), P.mt, FONT_MEDIUM, th->muted);
        font_draw_ellipsis(f, r, v[i], vx, kb_ty(cy, P.p), px + pw - (P.c ? P.pad + 12 : 30) - vx, P.p, FONT_SEMIBOLD, th->text);
    }
}

/* F-27: a file nothing opens gets a calm sheet with something to do. */
static void render_unsup(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    if (fs_count <= 0) return;
    fs_entry_ensure(fs_sel);
    const f_entry_t *e = &fs_entries[fs_sel];
    pm_t P = fs_pm();
    int pw = P.c ? 820 : 680, px = (SCREEN_W - pw) / 2, ph = P.c ? 236 + P.kh : 300, py = P.c ? (KB_CONTENT_H + TOPBAR_H - ph) / 2 : 190;
    int x = px + P.pad, iw = pw - 2 * P.pad;
    kb_panel(r, th, px, py, pw, ph);
    const char *ext = fs_fext(e->name);
    char t[96], sz[32], sub[320];
    if (ext[0]) snprintf(t, sizeof(t), "PocketOS can't open .%.40s files", ext);
    else snprintf(t, sizeof(t), "PocketOS can't open this file");
    font_draw_ellipsis(f, r, t, x, kb_ty(P.c ? py + 48 : py + 42, P.t), iw, P.t, FONT_SEMIBOLD, th->text);
    fs_fsize(sz, sizeof(sz), e->size, 0);
    int ly = P.c ? py + 104 : py + 96, isz = P.c ? 32 : 24, nx = P.c ? x + 44 : px + 64;
    sprite_icon(r, ICON_INFO, isz, x + (P.c ? 16 : 12), ly, th->muted);
    int szw = P.c ? font_measure_tnum(f, sz, P.s, FONT_MEDIUM) + 24 : 110;
    font_draw_ellipsis(f, r, e->name, nx, kb_ty(ly, P.p), px + pw - P.pad - szw - nx, P.p, FONT_SEMIBOLD, th->text);
    font_draw_tnum_right(f, r, sz, px + pw - P.pad, kb_ty(ly, P.s), P.s, FONT_MEDIUM, th->muted);
    snprintf(sub, sizeof(sub), "%s", e->kind == KIND_ROM ? "Games start from the games app."
                                     : "Open it on a computer, or keep it here.");
    font_draw_ellipsis(f, r, sub, x, kb_ty(P.c ? py + 150 : py + 140, P.s), iw, P.s, FONT_MEDIUM, th->muted);
    static const kb_btn_t k[3] = {{"Info", KEY_ALPHA, 0}, {"Move", KEY_ALPHA, 0}, {"Delete", KEY_DNG, 0}};
    kb_buttons_fill(r, f, th, x, P.c ? py + ph - P.pad - P.kh : py + ph - 100, iw, P.kh, P.p, k, 3, fs_unsup_sel);
}

/* Delete confirmation: the named question, "you can restore it from trash"
 * (or "can't be undone"), cancel / delete keys with cancel focused first (fs_del_sel). */
static void render_del(app_ctx_t *ctx, SDL_Renderer *r) {
    int trash = fs_del_trash();
    char t[320];
    fs_del_title(t, sizeof(t));
    const kb_btn_t k[2] = {{"Cancel", KEY_ESC, 0}, {trash ? "Move to trash" : "Delete", KEY_DNG, KB_BTN_ICON(ICON_TRASH)}};
    fs_ask_sheet(ctx, r, t, trash ? "You can restore it from trash." : "This can't be undone.", k, fs_del_sel);
}

void fs_render_sheet(app_ctx_t *ctx, SDL_Renderer *r) {
    if (fs_sheet == SHEET_DEL) { render_del(ctx, r); return; }
    if (fs_sheet == SHEET_OPS) render_ops(ctx, r);
    else if (fs_sheet == SHEET_INFO) render_info(ctx, r);
    else if (fs_sheet == SHEET_UNSUP) render_unsup(ctx, r);
    else if (fs_sheet == SHEET_NAME) fs_name_render(ctx, r);
    else if (fs_sheet == SHEET_NETFORM) fs_form_render(ctx, r);
}
