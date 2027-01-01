/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* About this book: a read-only sheet from Y on the shelf and on reading now.
 * The whole title on up to three lines, then what is known without opening
 * the book: author, kind, how far it is read, when it was last open, its
 * bookmarks, file, folder and size. The file is looked at once, when the
 * sheet opens (one stat, and the small position file for the bookmarks). */
#include "domains/ebook/ebook_dots.h"
#include "domains/ebook/ebook_store.h"
#include "core/fsx.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/recents.h"
#include "core/types.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define ROWS 8
static struct { const char *label; char value[300]; } g_row[ROWS];
static char g_title[96];
static int  g_n, g_open, g_idx;

static void add(const char *label, const char *value) {
    if (!value || !value[0] || g_n >= ROWS) return;
    g_row[g_n].label = label;
    snprintf(g_row[g_n++].value, sizeof(g_row[0].value), "%.299s", value);
}

void eb_about_open(const book_t *b, int book_idx) {
    char v[300], fm[8];
    snprintf(g_title, sizeof(g_title), "%s", b->title);
    g_n = 0; g_open = 1; g_idx = book_idx;
    if (eb_has_author(b)) add("Author", b->author);
    kb_upper(fm, sizeof(fm), b->fmt);
    snprintf(v, sizeof(v), b->kind == BK_COMIC ? "Comic (%s)" : b->kind == BK_PDF ? "Document (%s)" : "Book (%s)", fm);
    add("Kind", v);
    eb_book_status(b, v, sizeof(v));
    add("Progress", v);
    time_t ts = eb_book_when(book_idx);
    if (ts > 0) { recents_fmt_when(ts, v, sizeof(v)); kb_sentence(v, sizeof(v), v); add("Last read", v); }
    if (!b->path[0]) return;
    es_state_t *st = malloc(sizeof(*st));   /* bookmarks: the count is all that is shown */
    if (st && es_state_load(b->path, st) && st->nmarks > 0) { snprintf(v, sizeof(v), "%d", st->nmarks); add("Bookmarks", v); }
    free(st);
    const char *sl = strrchr(b->path, '/'), *root = getenv("POCKET_FILES_ROOT");
    add("File", sl ? sl + 1 : b->path);
    if (!root || !root[0]) root = "/mnt/SD1";
    size_t rl = strlen(root), dl = sl ? (size_t)(sl - b->path) : 0;
    if (dl > rl && !strncmp(b->path, root, rl) && b->path[rl] == '/') snprintf(v, sizeof(v), "SD1%.*s", (int)(dl - rl), b->path + rl);
    else snprintf(v, sizeof(v), "%.*s", (int)dl, b->path);
    add("Folder", v);
    struct stat sb;
    if (stat(b->path, &sb) == 0) {
        char sz[24];
        str_size(sz, sizeof(sz), (long long)sb.st_size);
        kb_copy(v, sizeof(v), sz);
        add("Size", v);
    }
}

int  eb_about_is_open(void) { return g_open; }
void eb_about_action(input_action_t act) { if (act == ACT_BACK || act == ACT_SEC || act == ACT_CONFIRM) g_open = 0; }

/* The new look: a page, the title as its first row. */
static void draw_dots(app_ctx_t *ctx, SDL_Renderer *r) {
    ebd_fact_t f[ROWS + 1] = {{"Title", g_title, 3}};
    if (g_idx < 0 || g_idx >= eb_book_cnt) return;
    for (int i = 0; i < g_n; ++i) f[i + 1] = (ebd_fact_t){g_row[i].label, g_row[i].value, !strcmp(g_row[i].label, "Author") || !strcmp(g_row[i].label, "File") || !strcmp(g_row[i].label, "Folder") ? 2 : 1};
    ebd_about(ctx, r, &eb_books[g_idx], f, g_n + 1);
}

void eb_about_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (!g_open) return;
    if (ui_dots()) { draw_dots(ctx, r); return; }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = ui_console(), tp = ui_title_px(), tl = tp + 8, px = con ? ui_px(22) : 18, rh = con ? ui_px(40) : 32;
    int w = con ? 860 : 680, pad = con ? 32 : 28, vx = con ? ui_px(190) : 150, iw = w - 2 * pad;
    int lines = kb_wrap(NULL, f, g_title, 0, 0, iw, tp, tl, 3, FONT_BOLD, th->text);
    int head = pad + lines * tl + 10, h = head + g_n * rh + pad - 8;
    int x = ui_centre_x(w), y = ui_centre_y(h);
    kb_panel(r, th, x, y, w, h);
    kb_wrap(r, f, g_title, x + pad, y + pad - 2, iw, tp, tl, 3, FONT_BOLD, th->text);
    for (int i = 0; i < g_n; ++i) {
        int cy = y + head + i * rh + rh / 2;
        font_draw(f, r, g_row[i].label, x + pad, kb_ty(cy, px), px, FONT_MEDIUM, th->muted);
        font_draw_ellipsis(f, r, g_row[i].value, x + pad + vx, kb_ty(cy, px), iw - vx, px, FONT_SEMIBOLD, th->text);
    }
}
