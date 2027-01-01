/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Files in the new look: the menu of a file, its details, the text viewer and the questions (files_dots.h). */
#include "domains/files/files_dots.h"
#include "domains/files/files_text.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

/* Like dk_ask(), with two or three keys and room under them. */
int fs_dots_choice(const dk_t *k, const char *title, const char *body, const char *const *keys, int n, int sel, int danger, int extra) {
    const int w = 764, pad = 38, x = (SCREEN_W - w) / 2;
    const theme_t *th = k->th;
    dk_t dry = {NULL, k->f, th};
    int kh = ui_px(72), px = ui_px(23), tw = dk_title(&dry, title, 0, 0, w - 2 * pad, 44, 30, 2, th->text);
    int bh = dk_text(&dry, body, 0, 0, w - 2 * pad, 22, 4, FONT_MEDIUM, th->text), h = 34 + tw + 14 + bh + 30 + kh + 20 + extra;
    int y = (DK_BOT - h) / 2, kw = (w - 40 - 12 * (n - 1)) / n, by = y + h - extra - 20 - kh;
    if (y < 6) y = 6;
    kb_veil(k->r, th, 0, 0, SCREEN_W, DK_BOT);
    draw_rrect(k->r, x, y, w, h, 26, th->surface);
    dk_title(k, title, x + pad, y + 34, w - 2 * pad, 44, 30, 2, th->text);
    dk_text(k, body, x + pad, y + 34 + tw + 14, w - 2 * pad, 22, 4, FONT_MEDIUM, th->muted);
    for (int i = 0; i < n; ++i) {
        int bx = x + 20 + i * (kw + 12), on = i == sel, red = danger && i == n - 1;
        draw_rrect(k->r, bx, by, kw, kh, 18, !on ? th->surface_2 : red ? th->danger : th->inv_fill);
        SDL_Color c = !on ? (red ? th->danger_ink : th->text) : red ? th->danger_fg : th->inv_fg;
        int lp = px, lw;
        while ((lw = font_measure(k->f, keys[i], lp, FONT_SEMIBOLD)) > kw - 16 && lp > 16) --lp;
        if (lw > kw - 16) lw = kw - 16;
        font_draw_ellipsis(k->f, k->r, keys[i], bx + (kw - lw) / 2, kb_ty(by + kh / 2, lp), lw + 1, lp, FONT_SEMIBOLD, c);
    }
    return by + kh;
}

static void menu(const dk_t *k) {
    static const char *const pic[] = {[OP_PLAY] = "play", [OP_COPY] = "cards", [OP_MOVE] = "swap", [OP_RENAME] = "text", [OP_NEWDIR] = "folder", [OP_SELALL] = "tick",
                                      [OP_INFO] = "list", [OP_DELETE] = "bin", [OP_PASTE] = "load", [OP_XFER] = "wave", [OP_WALL] = "pict", [OP_DROP] = "box"};
    dk_row_t row[16];
    char lbl[16][32], t[64];
    int n = fs_ops_count(), sc = fs_sel_count(), playing = fs_sel_has_playing();
    if (n > 16) n = 16;
    for (int i = 0; i < n; ++i) {
        int id = fs_ops_id(i), dim = fs_ops_dim(id);
        str_copy(lbl[i], sizeof(lbl[i]), id == OP_INFO ? "Details" : fs_ops_label(id));
        row[i] = (dk_row_t){.label = lbl[i], .pic = pic[id], .off = dim, .danger = id == OP_DELETE && !dim, .go = id == OP_INFO || id == OP_XFER,
                            .value = dim && playing && (id == OP_MOVE || id == OP_DELETE || id == OP_RENAME) ? "Playing" : NULL};
    }
    snprintf(t, sizeof(t), "%d marked", sc);
    dk_menu(k, sc > 0 ? t : fs_count - fs_has_parent() > 0 ? fs_entries[fs_sel].name : "This folder", row, n, fs_ops_sel);
}

void fs_dots_sheet(app_ctx_t *ctx, const dk_t *k) {
    (void)ctx;
    char t[340], b[400], sz[32];
    if (fs_sheet == SHEET_OPS) menu(k);
    else if (fs_sheet == SHEET_DEL) {
        int trash = fs_del_trash();
        fs_del_title(t, sizeof(t));
        dk_ask(k, t, trash ? "You can put it back from the trash for 30 days." : "This can't be undone.", "Cancel", trash ? "Move to trash" : "Delete", fs_del_sel, 1);
    } else if (fs_sheet == SHEET_UNSUP && fs_count > 0) {
        static const char *const keys[3] = {"Details", "Move", "Delete"};
        const f_entry_t *e = &fs_entries[fs_sel];
        const char *ext = fs_fext(e->name);
        fs_entry_ensure(fs_sel);
        if (ext[0]) snprintf(t, sizeof(t), "PocketOS can't open .%.40s files", ext);
        else snprintf(t, sizeof(t), "PocketOS can't open this file");
        fs_fsize(sz, sizeof(sz), e->size, 0);
        snprintf(b, sizeof(b), "%s, %s. %s", e->name, sz, e->kind == KIND_ROM ? "Games start from the Games app." : "Open it on a computer, or keep it here.");
        fs_dots_choice(k, t, b, keys, 3, fs_unsup_sel, 1, 0);
    }
}

/* ---- details ---- */

typedef struct { const dk_t *k; int y; } facts_t;
static void fact(facts_t *f, const char *name, const char *value) {
    int h = FD_ROW;
    dk_row(f->k, (SDL_Rect){FD_X, f->y, FD_W, h}, &(dk_row_t){.label = name, .value = value}, 0, 0);
    f->y += h + 3;
}

void fs_dots_details(const dk_t *k) {
    char a[96], b[64], where[MAX_P];
    int sc = fs_sel_count();
    facts_t f = {k, 84};
    if (fs_count <= 0) return;
    dk_head(k, "Details", NULL);
    dk_tile(k, (SDL_Rect){646, 83, 372, 615});
    if (sc > 0) {   /* what is marked: how many, and the size of its files (folders are not walked) */
        long long sum = 0;
        int dirs = 0;
        for (int i = 0; i < fs_count; ++i) if (fs_entries[i].selected) { fs_entry_ensure(i); if (fs_entries[i].is_dir) dirs++; else sum += fs_entries[i].size; }
        snprintf(a, sizeof(a), "%d", sc - dirs);
        fact(&f, "Files", a);
        fs_fsize(b, sizeof(b), (off_t)sum, 0);
        fact(&f, "Their size", b);
        if (dirs) { snprintf(a, sizeof(a), "%d", dirs); fact(&f, "Folders", a); }
        fs_dots_big(k, dirs == sc ? KIND_DIR : KIND_OTHER, 832, 300);
        snprintf(a, sizeof(a), "%d marked", sc);
        int y = 500 + dk_title(k, a, 668, 500, 330, 38, 28, 2, k->th->text) + 8;
        if (dirs) dk_text(k, "Details of one folder also show its size", 668, y, 330, 19, 3, FONT_MEDIUM, k->th->muted);
        return;
    }
    fs_entry_ensure(fs_sel);
    const f_entry_t *e = &fs_entries[fs_sel];
    fact(&f, "Name", e->name);
    if (e->is_dir) {
        long long sum = 0;
        int nf = 0, nd = 0, st = xf_size_get(&sum, &nf, &nd);
        fact(&f, "Kind", "Folder");
        fs_fsize(b, sizeof(b), (off_t)sum, 0);
        fact(&f, st == 1 ? "Size so far" : "Size", st ? b : "\xE2\x80\xA6");
        if (nd) snprintf(a, sizeof(a), "%d file%s, %d folder%s", nf, nf == 1 ? "" : "s", nd, nd == 1 ? "" : "s");
        else snprintf(a, sizeof(a), "%d file%s", nf, nf == 1 ? "" : "s");
        fact(&f, "In it", st == 1 ? "Counting\xE2\x80\xA6" : a);
    } else {
        snprintf(a, sizeof(a), "%s, %s", fs_dots_kind(e->kind), fs_ktag(e));
        fact(&f, "Kind", a);
        fs_fsize(b, sizeof(b), e->size, 0);
        fact(&f, "Size", b);
    }
    struct tm t;
    if (localtime_r(&e->mtime, &t) && strftime(a, sizeof(a), "%d %b %Y, %H:%M", &t)) fact(&f, "Changed", a[0] == '0' ? a + 1 : a);
    fact(&f, "Access", e->writable ? "Read and write" : "Read only");
    fs_card_path(where, sizeof(where), fs_cwd);
    fact(&f, "Where", where);
    fs_dots_big(k, e->kind, 832, 300);
    dk_title(k, e->name, 668, 500, 330, 38, 26, 4, k->th->text);
}

/* ---- text viewer ---- */

void fs_dots_text(app_ctx_t *ctx, SDL_Renderer *r) {
    dk_t k = {r, app_font(ctx), app_theme(ctx)};
    char sz[32], meta[96];
    int mp = ui_px(18), np = ui_px(27);
    if (ft.notext) { dk_empty(&k, FD_FULL, "books", "Is this text?", "It doesn't look like it: it may be a program or a picture, and then it shows only symbols."); return; }
    if (ft.size == 0 || (ft.n <= 1 && ft.buf && !ft.buf[0])) { dk_empty(&k, FD_FULL, "books", "An empty file", "There is nothing in it to show."); return; }
    fs_fsize(sz, sizeof(sz), (off_t)ft.size, 0);
    snprintf(meta, sizeof(meta), "%s, %d%s line%s%s", sz, ft.lines, ft.trunc ? "+" : "", ft.lines == 1 && !ft.trunc ? "" : "s", ft.latin1 ? ", Latin-1" : "");
    int mw = font_measure(k.f, meta, mp, FONT_MEDIUM);
    font_draw_ellipsis(k.f, r, ft.name, 26, kb_ty(44, np), SCREEN_W - 52 - mw - 24, np, FONT_SEMIBOLD, k.th->text);
    font_draw_right(k.f, r, meta, SCREEN_W - 24, kb_ty(44, mp), mp, FONT_MEDIUM, k.th->muted);
    dk_tile(&k, (SDL_Rect){6, 83, 1012, 615});
    ft_page(ctx, r);
}
