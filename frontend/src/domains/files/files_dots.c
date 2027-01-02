/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Draws Files in the new look: the cards, a folder with what is chosen beside it, and which page is on top (files_dots.h). */
#include "domains/files/files_dots.h"
#include "domains/files/files_netfs.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* ---- pictures ---- */

const char *fs_dots_kind(fkind_t k) {
    static const char *const n[] = {"Folder", "Song", "Video", "Book", "Picture", "Game", "Text", "File"};
    return n[k <= KIND_OTHER ? k : KIND_OTHER];
}
const char *fs_dots_pic(fkind_t k) {
    static const char *const n[] = {"folder", "wave", "tv", "book", "pict", "pad", "text", "box"};
    return n[k <= KIND_OTHER ? k : KIND_OTHER];
}

/* A folder with two sheets that look out of it. */
void fs_dots_folder(const dk_t *k, int x, int y) {
    if (!dots_have(k->r, "fs sheet") && dots_open(114, 134)) {
        for (int i = 0; i < 14; ++i) for (int j = 0; j < 12; ++j) dots_put((float)i * 7.84f + 4, (float)j * 8 + (float)i * 2.4f + 4, 4);
        dots_close(k->r, "fs sheet");
    }
    if (!dots_have(k->r, "fs folder") && dots_open(137, 105)) {
        for (int j = 0; j < 13; ++j) for (int i = 0; i < 17; ++i) if (j > 1 || i < 7) dots_put((float)i * 8 + 4, (float)j * 8 + 4, 6.9f);
        dots_close(k->r, "fs folder");
    }
    dots_show(k->r, "fs sheet", x + 164, y - 6, k->th->control);
    dots_show(k->r, "fs sheet", x + 130, y + 14, k->th->muted);
    dots_show(k->r, "fs folder", x, y + 34, kb_focus_suppressed() ? k->th->text : k->th->inv_fill);
}

void fs_dots_big(const dk_t *k, fkind_t kind, int cx, int cy) {
    if (kind == KIND_DIR) fs_dots_folder(k, cx - 138, cy - 84);
    else dots_pic(k->r, fs_dots_pic(kind), cx, cy, 13, k->th->text, DOTS_CENTER);
}

/* ---- rows ---- */

void fs_dots_switch(const dk_t *k, int rx, int cy, int on, int foc) {
    int px = ui_px(19);
    dots_field(k->r, rx - 39, cy - 6, 3, 1, on ? 3 : 0, 13, 0.8f, kb_row_fg(k->th, foc), kb_row_focused(foc) ? DOTS_FOC_OFF : k->th->control);
    font_draw_right(k->f, k->r, on ? "On" : "Off", rx - 53, kb_ty(cy, px), px, FONT_MEDIUM, on ? kb_row_fg(k->th, foc) : kb_row_muted(k->th, foc));
}

/* ---- the page ---- */

#define LIST_Y 118

static int holding(void) { return fs_clip_mode != CLIP_NONE && !fs_marking(); }
static int list_h(void) { return DK_BOT - 6 - LIST_Y - (holding() ? ui_px(56) + 8 : 0); }
int fs_dots_page_rows(void) { return ui_rows_fit(list_h(), FD_ROW, 2); }

/* "Files" large, where it is and how many at its right. */
static void head(const dk_t *k, const char *where, const char *count) {
    int px = ui_px(20), left = 24 + dots_text_w("Files", 7.4f) + 28, rx = 632, w;
    dots_text(k->r, "Files", 24, 24, 7.4f, k->th->text, DOTS_LEFT);
    if ((w = font_measure(k->f, where, px, FONT_MEDIUM)) > rx - left) w = rx - left;
    font_draw_ellipsis(k->f, k->r, where, rx - w, kb_ty(44, px), w + 1, px, FONT_MEDIUM, k->th->muted);
    font_draw_right(k->f, k->r, count, rx, kb_ty(44 + px * 3 / 2, px), px, FONT_MEDIUM, k->th->muted);
}

/* "SD1 / roms / gba"; when that is too long, the way there is left out: "SD1 / … / gba". */
static void where_text(const dk_t *k, char *o, size_t c) {
    char dn[32];
    fs_drive_label(dn, sizeof(dn));
    const char *p = fs_crumb_path();
    size_t n = (size_t)snprintf(o, c, "%s", dn);
    for (int at = 1; *p && n + 4 < c; ++p) {
        if (*p == '/') { at = 1; continue; }
        if (at) n += (size_t)snprintf(o + n, c - n, " / ");
        at = 0;
        o[n++] = *p; o[n] = '\0';
    }
    char *last = strrchr(o, '/');
    if (last && last - o > (long)strlen(dn) + 1 && font_measure(k->f, o, ui_px(20), FONT_MEDIUM) > 400) {
        char tail[FS_NAME];
        str_copy(tail, sizeof(tail), last);
        snprintf(o, c, "%s / \xE2\x80\xA6 %s", dn, tail);
    }
}

/* The card: what is used is solid, what is free is dots. */
static void card_tile(const dk_t *k, const fs_card_t *c) {
    const int x = 684, w = 316;
    const theme_t *th = k->th;
    char s[48];
    dk_tile(k, (SDL_Rect){670, 6, 348, 244});
    snprintf(s, sizeof(s), "%s, %s", c->name, c->role[0] == 'P' ? "primary card" : "media card");
    int lp = ui_px(19);
    if (!c->have || c->total <= 0) {
        dk_title(k, c->have ? "Inserted" : c->space, x, 34, w, 40, 26, 2, th->text);
        font_draw_ellipsis(k->f, k->r, s, x, kb_ty(222, lp), w, lp, FONT_MEDIUM, th->muted);
        return;
    }
    int whole = c->avail >= 10, tp = 19;
    double used = c->total - c->avail;
    snprintf(s, sizeof(s), whole ? "%.0f" : "%.1f", c->avail);
    float p = strlen(s) > 3 ? 6.6f : strlen(s) > 2 ? 8 : 9;
    dots_text(k->r, s, x, 34, p, th->text, DOTS_LEFT);
    int nx = x + dots_text_w(s, p) + 14, by = 34 + (int)(p * 9), gp = 26;
    font_draw_ellipsis(k->f, k->r, "GB free", nx, by - gp, x + w - nx, gp, FONT_SEMIBOLD, th->text);
    snprintf(s, sizeof(s), "%.0f GB", c->total);
    font_draw_right(k->f, k->r, s, x + w, kb_ty(46, tp), tp, FONT_MONO, th->muted);
    int u = (int)(used / c->total * w);
    if (u < 28) u = 28;
    if (u > w) u = w;
    draw_rrect(k->r, x, 142, u, 28, 14, th->text);
    if (!c->low) draw_disc(k->r, x + u - 14, 156, 12, DOTS_LIVE);   /* how far it is filled */
    if (c->low) { draw_rrect(k->r, x + u - 40, 142, 40, 28, 14, th->danger); draw_rect(k->r, x + u - 40, 142, 20, 28, th->danger); }
    int cols = (w - u - 9) / 9;
    if (cols > 0) dots_field(k->r, x + u + 9, 143, cols, 3, 0, 9, 0.5f, th->muted, th->muted);
    snprintf(s, sizeof(s), used < 10 ? "%.1f GB used%s" : "%.0f GB used%s", used, c->low ? ", nearly full" : "");
    font_draw_ellipsis(k->f, k->r, s, x, kb_ty(196, lp), w, lp, FONT_MEDIUM, c->low ? th->danger_ink : th->muted);
    if (lp > 22) return;   /* large text: the list says which card it is */
    snprintf(s, sizeof(s), "%s, %s", c->name, c->role[0] == 'P' ? "primary card" : "media card");
    font_draw_ellipsis(k->f, k->r, s, x, kb_ty(196 + lp * 3 / 2, lp), w, lp, FONT_MEDIUM, th->muted);
}

/* The server whose folder is open. */
static void server_tile(const dk_t *k) {
    dk_tile(k, (SDL_Rect){670, 6, 348, 244});
    dk_art(k, "server", 844, 100, 6.2f);
    const nf_server_t *s = nf_find(fs_remote_id);
    int y = 190 + dk_title(k, fs_drive_name, 684, 182, 316, 26, 20, 1, k->th->text) - 4;
    if (s) dk_text(k, s->host, 684, y, 316, 17, 1, FONT_MEDIUM, k->th->muted);
}

/* The chosen file or folder, large, with what is known about it. */
static void item_tile(const dk_t *k, const f_entry_t *e) {
    const int x = 684, w = 316;
    char a[64], b[32];
    dk_tile(k, (SDL_Rect){670, 262, 348, 436});
    fs_dots_big(k, e->kind, 844, 370);
    int up = !strcmp(e->name, ".."), n = up || e->is_dir ? 1 : 2, lh = ui_px(27);
    if (up) { dk_text(k, "Up one folder", x, 484, w, 20, 2, FONT_SEMIBOLD, k->th->text); return; }
    int facts = n + (e->statd && e->mtime > 0) + (e->statd && !e->writable), room = (682 - facts * lh - 484) / lh;
    int y = 484 + dk_text(k, e->name, x, 484, w, 20, room > 3 ? 3 : room < 1 ? 1 : room, FONT_SEMIBOLD, k->th->text) + 10 + lh / 2;
    if (e->is_dir) dk_fact(k, x, y, w, "Folder", NULL);
    else {
        fs_fsize(b, sizeof(b), e->size, 0);
        dk_fact(k, x, y, w, fs_dots_kind(e->kind), b);
        dk_fact(k, x, y += lh, w, "Type", fs_ktag(e));
    }
    struct tm t;
    if (e->statd && e->mtime > 0 && localtime_r(&e->mtime, &t) && strftime(a, sizeof(a), "%d %b %Y", &t)) dk_fact(k, x, y += lh, w, "Changed", a[0] == '0' ? a + 1 : a);
    if (e->statd && !e->writable) dk_fact(k, x, y + lh, w, "Access", "Read only");
}

/* What is held for pasting, under the list. */
static void held(const dk_t *k) {
    int h = ui_px(56), y = DK_BOT - 6 - h, cy = y + h / 2, px = ui_px(19);
    char s[FS_NAME + 32];
    if (fs_clip_n == 1) snprintf(s, sizeof(s), "%s: %s", fs_clip_mode == CLIP_COPY ? "To copy" : "To move", fs_clip_names[0]);
    else snprintf(s, sizeof(s), "%s: %d items", fs_clip_mode == CLIP_COPY ? "To copy" : "To move", fs_clip_n);
    draw_rrect(k->r, FD_X, y, FD_W, h, 16, DOTS_ON);
    int pw = font_measure(k->f, "Paste", px, FONT_SEMIBOLD), cw = kb_keychip(NULL, k->f, k->th, 0, 0, "Y"), rx = FD_X + FD_W - 18 - pw;
    font_draw(k->f, k->r, "Paste", rx, kb_ty(cy, px), px, FONT_SEMIBOLD, k->th->text);
    kb_keychip(k->r, k->f, k->th, rx - 10 - cw, cy - ui_m()->keycap_h / 2, "Y");
    font_draw_ellipsis(k->f, k->r, s, FD_X + 18, kb_ty(cy, px), rx - cw - 40 - FD_X, px, FONT_SEMIBOLD, k->th->text);
}

static void roots(const dk_t *k) {
    int nc, nt = fs_trash_rows(), at = fs_root_sel;
    const fs_card_t *card = fs_cards(&nc);
    head(k, nc > 1 ? "2 cards" : "1 card", "");
    if (at > nc + nt - 1) at = 0;
    int bin = at >= nc, card_no = bin ? fs_trash_row_card(at - nc) : at, h = FD_ROW2, y = LIST_Y;
    char sub[48];
    for (int i = 0; i < nc + nt; ++i, y += h + 4) {
        SDL_Rect q = {FD_X, y, FD_W, h};
        if (i < nc) {
            char v[32] = "";
            if (card[i].have && card[i].total > 0) snprintf(v, sizeof(v), card[i].avail < 10 ? "%.1f GB free" : "%.0f GB free", card[i].avail);
            dk_row(k, q, &(dk_row_t){.pic = "card", .label = card[i].name, .sub = card[i].role, .value = v[0] ? v : card[i].space, .go = 1, .off = !card[i].have}, i == at, i == nc + nt - 1);
        } else {
            fs_trash_row_text(i - nc, sub, sizeof(sub));
            dk_row(k, q, &(dk_row_t){.pic = "bin", .label = "Trash", .sub = sub, .go = 1}, i == at, i == nc + nt - 1);
        }
    }
    card_tile(k, &card[card_no < nc ? card_no : 0]);
    dk_tile(k, (SDL_Rect){670, 262, 348, 436});
    dk_art(k, bin ? "trash" : "card", 844, 400, 7.6f);
    int ty = 524 + dk_title(k, bin ? "Trash" : card[card_no].name, 684, 524, 316, 38, 26, 1, k->th->text) + 8;
    dk_text(k, bin ? "What you delete waits here for 30 days" : !card[card_no].have ? "Push the card in until it clicks" : card_no ? "Your second card" : "Games, music, films, photos and books",
            684, ty, 316, 19, 3, FONT_MEDIUM, k->th->muted);
}

static void browse(const dk_t *k) {
    if (fs_count - fs_has_parent() <= 0) {
        if (fs_remote) { fs_dots_net_empty(k); return; }
        int ok = access(fs_cwd, R_OK) == 0;
        dk_empty(k, FD_FULL, ok ? "folder" : "card", ok ? "An empty folder" : "No card found",
                 ok ? "Copy files here from a computer, or go back." : "Push the card in until it clicks. It may also have a format PocketOS can't read.");
        return;
    }
    char where[MAX_P + 64], count[64];
    where_text(k, where, sizeof(where));
    if (fs_marking()) snprintf(count, sizeof(count), "%d of %d marked", fs_sel_count(), fs_count - fs_has_parent());
    else { fs_count_label(count, sizeof(count)); if (fs_count - fs_has_parent() == 1) str_copy(count, sizeof(count), "1 item"); }
    head(k, where, count);
    int vis = fs_dots_page_rows(), first = fs_first_row(vis), rh = FD_ROW;
    for (int i = first; i < fs_count && i < first + vis; ++i) {
        fs_entry_ensure(i);   /* lazy stat: only rows on screen */
        const f_entry_t *e = &fs_entries[i];
        char sz[32] = "";
        int up = !strcmp(e->name, ".."), play = fs_is_playing(e);
        if (e->selected) str_copy(sz, sizeof(sz), "Marked");
        else if (play) str_copy(sz, sizeof(sz), "Playing");
        else if (!e->is_dir) fs_fsize(sz, sizeof(sz), e->size, 0);
        dk_row_t row = {.pic = e->selected ? "tick" : up ? "back" : fs_dots_pic(e->kind), .label = up ? "Up one folder" : e->name, .value = sz, .go = e->is_dir && !up, .live = play && !e->selected};
        dk_row(k, (SDL_Rect){FD_X, LIST_Y + (i - first) * (rh + 2), FD_W, rh}, &row, i == fs_sel, i == fs_count - 1 || i == first + vis - 1);
    }
    if (holding()) held(k);
    int nc;
    const fs_card_t *card = fs_cards(&nc);
    if (fs_remote) server_tile(k);
    else card_tile(k, &card[strcmp(fs_drive_name, "SD2") == 0]);
    item_tile(k, &fs_entries[fs_sel < fs_count ? fs_sel : 0]);
}

static void page(app_ctx_t *ctx, const dk_t *k) {
    if (fs_lvl == LVL_TRASH) fs_dots_trash(ctx, k);
    else if (fs_lvl == LVL_BROWSE) browse(k);
    else if (fs_tab == TAB_COMP) fs_dots_web(k);
    else if (fs_tab == TAB_NET) fs_dots_net(k);
    else roots(k);
}

void fs_dots_render(app_ctx_t *ctx, SDL_Renderer *r) {
    dk_t k = {r, app_font(ctx), app_theme(ctx)};
    int xfer = fs_xfer_modal() || fs_sheet == SHEET_XFER || fs_sheet == SHEET_RESULT;
    int over = xfer || fs_sheet == SHEET_OPS || fs_sheet == SHEET_DEL || fs_sheet == SHEET_UNSUP;
    if (over) kb_focus_suppress(1);
    if (fs_sheet == SHEET_TEXT) fs_dots_text(ctx, r);
    else if (fs_sheet == SHEET_INFO) fs_dots_details(&k);
    else if (fs_sheet == SHEET_NAME) fs_name_render(ctx, r);
    else if (fs_sheet == SHEET_NETFORM) fs_dots_form(ctx, &k);
    else page(ctx, &k);
    if (!over) return;
    kb_focus_suppress(0);
    if (xfer) fs_dots_xfer(&k);
    else fs_dots_sheet(ctx, &k);
}

/* ---- words under the page ---- */

static void swap(char *s, size_t cap, const char *from, const char *to) {
    char *at = strstr(s, from), rest[200];
    if (!at) return;
    str_copy(rest, sizeof(rest), at + strlen(from));
    snprintf(at, cap - (size_t)(at - s), "%s%s", to, rest);
}

const char *fs_dots_hint(const char *h) {
    static char b[240];
    if (!h) return h;
    if (fs_sheet == SHEET_OPS) return "[A] Choose   [B] Close";
    if (fs_sheet == SHEET_INFO) return "[B] Back";
    if (fs_sheet == SHEET_XFER && !fs_xfer_modal()) return "[B] Close";
    str_copy(b, sizeof(b), h);
    static const char *const tab[TAB_COUNT] = {"[L1] Companion   [R1] Network", "[L1] Files   [R1] Companion", "[L1] Network   [R1] Files"};
    if (!strncmp(b, "[L1/R1] Tab", 11)) {   /* the names of what is left and right of it, after what A does */
        char *rest = b + 11, *back = strstr(b, "[B]");
        char t[240];
        while (*rest == ' ') ++rest;
        if (back) { char tail[40]; str_copy(tail, sizeof(tail), back); *back = '\0'; snprintf(t, sizeof(t), "%s%s   %s", rest, tab[fs_tab], tail); str_copy(b, sizeof(b), t); }
    }
    swap(b, sizeof(b), "File Ops", "Options");
    if (fs_lvl == LVL_ROOTS && fs_tab == TAB_NET && fs_dots_net_none()) swap(b, sizeof(b), "[A] Search", "[A] Find servers   [X] Add by address");
    if (fs_lvl == LVL_BROWSE && fs_sheet == SHEET_NONE && !fs_xfer_modal() && !fs_remote && fs_count - fs_has_parent() <= 0)
        return fs_clip_mode != CLIP_NONE ? "[Y] Paste, options   [B] Back" : "[Y] Options   [B] Back";
    return b;
}
