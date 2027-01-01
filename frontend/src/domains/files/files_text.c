/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Files text viewer: load + normalise, wrap, scroll, keys (files_text.h).
 * Keys, as in the reader's comics and PDFs: Up / Down zoom (text size), L2 / R2
 * and the left stick scroll, Left / Right, L1 / R1 and A a screen, X the end /
 * the top, B back to the folder. */
#include "domains/files/files_text.h"
#include "core/kb.h"
#include "core/ui.h"
#include "core/vscroll.h"
#include "core/kb_form.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

ft_t ft;
static vscroll_t g_vs;

static const int ZOOM_PX[] = {16, 18, 20, 22, 24, 28, 32, 36, 42};
#define ZOOMS ((int)(sizeof(ZOOM_PX) / sizeof(ZOOM_PX[0])))
static int g_zoom = -1;   /* kept for the session; -1 the interface's own size */

static int zoom_def(void) { return ui_console() ? 4 : 2; }
int ft_px(void) { return ZOOM_PX[g_zoom < 0 ? zoom_def() : g_zoom]; }
int ft_step(void) { return ft_px() * 3 / 2; }

int ft_note_h(void) { return ft.trunc && !ft.notext ? (ui_meta_px()) + 24 : 0; }

void ft_area(int *x, int *y, int *w, int *h) {
    if (ui_dots()) { *x = 48; *w = SCREEN_W - 96; *y = 106 + ft_note_h(); *h = 684 - *y; return; }   /* the tile of files_dots_sheets.c */
    int top = ui_console() ? TOPBAR_H + 8 + 48 + 12 : 142;
    *x = 32 + 24; *w = SCREEN_W - 64 - 48;
    *y = top + 14 + ft_note_h(); *h = KB_CONTENT_H - 8 - 14 - *y;
}

/* ---- loading ---- */

static int valid_utf8(const unsigned char *s, size_t n, size_t *cut) {
    size_t i = 0;
    while (i < n) {
        unsigned c = s[i];
        size_t k = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
        if (!k || (k == 2 && c < 0xC2)) return 0;
        if (i + k > n) { *cut = i; return 1; }   /* a sequence cut by the read limit */
        for (size_t j = 1; j < k; ++j) if ((s[i + j] & 0xC0) != 0x80) return 0;
        i += k;
    }
    *cut = n;
    return 1;
}

static char  *g_out;
static size_t g_on, g_ocap;
static int    g_col, g_plen;   /* column (code points) and bytes of the current piece */

static int out_put(const char *p, size_t n) {
    if (g_on + n + 1 > g_ocap) {
        size_t nc = g_ocap ? g_ocap * 2 : 64 * 1024;
        while (nc < g_on + n + 1) nc *= 2;
        char *b = realloc(g_out, nc);
        if (!b) return -1;
        g_out = b; g_ocap = nc;
    }
    memcpy(g_out + g_on, p, n); g_on += n;
    return 0;
}

static int piece_start(int lno) {
    if (ft.n == ft.cap) {
        int nc = ft.cap ? ft.cap * 2 : 1024;
        int *a = realloc(ft.line, (size_t)nc * sizeof(int)), *b;
        if (!a) return -1;
        ft.line = a;
        if (!(b = realloc(ft.lno, (size_t)nc * sizeof(int)))) return -1;
        ft.lno = b; ft.cap = nc;
    }
    ft.line[ft.n] = (int)g_on; ft.lno[ft.n] = lno; ft.n++;
    g_col = g_plen = 0;
    return 0;
}

/* One code point (UTF-8 bytes p[0..k)) of the text into the current piece. */
static int emit(const char *p, size_t k, int lno) {
    if (g_plen + (int)k > FT_CHUNK) {   /* a very long line: next piece */
        if (out_put("", 1) || piece_start(lno)) return -1;
    }
    if (out_put(p, k)) return -1;
    g_plen += (int)k; g_col++;
    return 0;
}

static int normalise(const unsigned char *s, size_t n, int latin1) {
    int lno = 1;
    g_on = 0;
    if (piece_start(1)) return -1;
    size_t i = (!latin1 && n >= 3 && s[0] == 0xEF && s[1] == 0xBB && s[2] == 0xBF) ? 3 : 0;   /* BOM */
    while (i < n) {
        unsigned c = s[i];
        if (c == '\r' || c == '\n') {
            i += (c == '\r' && i + 1 < n && s[i + 1] == '\n') ? 2 : 1;   /* CR LF, CR or LF: one break */
            if (i >= n) break;   /* no empty line after the last break */
            if (out_put("", 1) || piece_start(++lno)) return -1;
            continue;
        }
        if (c == '\t') {
            int sp = 4 - g_col % 4;
            while (sp--) if (emit(" ", 1, lno)) return -1;
            i++; continue;
        }
        if (c == 0) { if (emit("?", 1, lno)) return -1; i++; continue; }   /* "view anyway" */
        if (c < 0x20 || c == 0x7F) { if (emit(" ", 1, lno)) return -1; i++; continue; }
        if (latin1 && c >= 0x80) {
            char u[2] = {(char)(0xC0 | (c >> 6)), (char)(0x80 | (c & 0x3F))};
            if (emit(u, 2, lno)) return -1;
            i++; continue;
        }
        size_t k = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4;
        if (i + k > n) break;
        if (emit((const char *)s + i, k, lno)) return -1;
        i += k;
    }
    if (out_put("", 1)) return -1;
    ft.lines = lno;
    return 0;
}

static void ft_free(void) {
    free(g_out); g_out = NULL; g_on = g_ocap = 0;
    free(ft.line); free(ft.lno);
    memset(&ft, 0, sizeof(ft));
}

/* Reads and lays out the file; 0 = ok. any: view a file with NUL bytes anyway. */
static int load(int any) {
    int fd = open(ft.path, O_RDONLY);
    if (fd < 0) return -1;
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) { close(fd); return -1; }
    size_t want = st.st_size > FT_CAP ? (size_t)FT_CAP : (size_t)st.st_size, got = 0;
    unsigned char *raw = malloc(want + 1);
    if (!raw) { close(fd); return -1; }
    while (got < want) {
        ssize_t r = read(fd, raw + got, want - got);
        if (r <= 0) break;
        got += (size_t)r;
    }
    close(fd);
    ft.size = st.st_size;
    ft.trunc = (long long)got < (long long)st.st_size;
    ft.notext = 0;
    if (!any) for (size_t i = 0; i < got && i < 4096; ++i) if (!raw[i]) { ft.notext = 1; break; }
    if (ft.notext) { free(raw); return 0; }
    size_t cut = got;
    ft.latin1 = !valid_utf8(raw, got, &cut);
    if (ft.latin1) cut = got;
    ft.n = 0;
    int rc = normalise(raw, cut, ft.latin1);
    free(raw);
    if (rc == 0) ft.buf = g_out;
    return rc;
}

void fs_text_open(app_ctx_t *ctx, const char *path, const char *name) {
    ft_free();
    vs_stop(&g_vs);
    str_copy(ft.path, sizeof(ft.path), path);
    str_copy(ft.name, sizeof(ft.name), name);
    if (load(0) != 0) { ft_free(); shell_toast(ctx, "Can't open this file", 1); return; }
    fs_sheet = SHEET_TEXT;
}

static void close_view(void) { ft_free(); fs_sheet = SHEET_NONE; }

/* ---- wrapping ---- */

static int g_adv[96], g_adv_px;   /* ASCII advances at g_adv_px */

static int cp_w(font_ctx_t *f, const char *p, size_t k, int px) {
    if (k == 1 && (unsigned char)p[0] >= 32 && (unsigned char)p[0] < 128) {
        if (g_adv_px != px) {
            for (int c = 32; c < 128; ++c) { char s[2] = {(char)c, 0}; g_adv[c - 32] = font_measure(f, s, px, FONT_REGULAR); }
            g_adv_px = px;
        }
        return g_adv[(unsigned char)p[0] - 32];
    }
    char s[5] = {0};
    memcpy(s, p, k < 4 ? k : 4);
    return font_measure(f, s, px, FONT_REGULAR);
}

int ft_rows(font_ctx_t *f, int i, int *starts, int max) {
    const char *s = ft.buf + ft.line[i];
    int x, y, w, h, px = ft_px(), cont = i > 0 && ft.lno[i] == ft.lno[i - 1];
    ft_area(&x, &y, &w, &h);
    int n = 0, pos = 0, len = (int)strlen(s);
    starts[n++] = 0;
    while (pos < len && n < max) {
        int lim = (n == 1 && !cont ? w : w - 24) - 4, acc = 0, brk = -1, p = pos;
        while (p < len) {
            unsigned c = (unsigned char)s[p];
            int k = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4;
            int cw = cp_w(f, s + p, (size_t)k, px);
            if (acc + cw > lim && p > pos) break;
            acc += cw; p += k;
            if (c == ' ') brk = p;   /* break after a space */
        }
        if (p >= len) break;
        pos = (brk > pos) ? brk : p;
        starts[n++] = pos;
    }
    return n;
}

/* ---- scrolling ---- */

static int g_st[FT_ROWS];

static int row_down(font_ctx_t *f) {
    int n = ft_rows(f, ft.top, g_st, FT_ROWS);
    if (ft.sub + 1 < n) { ft.sub++; return 1; }
    if (ft.top + 1 < ft.n) { ft.top++; ft.sub = 0; return 1; }
    return 0;
}
static int row_up(font_ctx_t *f) {
    if (ft.sub > 0) { ft.sub--; return 1; }
    if (ft.top <= 0) return 0;
    ft.top--; ft.sub = ft_rows(f, ft.top, g_st, FT_ROWS) - 1;
    return 1;
}
/* Moves by d px over whole rows; the px really moved (the last row stays at the top at most). */
static int shift(font_ctx_t *f, int d) {
    int step = ft_step(), got = d;
    ft.off += d;
    while (ft.off < 0) {
        if (row_up(f)) ft.off += step;
        else { got -= ft.off; ft.off = 0; }
    }
    while (ft.off >= step) {
        if (row_down(f)) ft.off -= step;
        else { got -= ft.off - (step - 1); ft.off = step - 1; }
    }
    return got;
}

/* Empty px below the last row, <= 0 when the text goes on to the bottom edge. */
static int gap_below(font_ctx_t *f) {
    int x, y, w, h, step = ft_step();
    ft_area(&x, &y, &w, &h);
    long left = -(long)ft.off;
    for (int i = ft.top, sub = ft.sub; i < ft.n && left <= h; ++i, sub = 0) left += (long)(ft_rows(f, i, g_st, FT_ROWS) - sub) * step;
    return (int)(h - left);
}

static int scroll(font_ctx_t *f, int d) {
    int got = shift(f, d), gap = d > 0 ? gap_below(f) : 0;
    return gap > 0 ? got + shift(f, -gap) : got;
}

static void go_end(font_ctx_t *f) {
    ft.top = ft.n - 1; ft.sub = ft_rows(f, ft.top, g_st, FT_ROWS) - 1; ft.off = 0;
    int gap = gap_below(f);
    if (gap > 0) shift(f, -gap);
}

/* The words at the top of the screen stay there. */
static void zoom(app_ctx_t *ctx, int d) {
    font_ctx_t *f = app_font(ctx);
    int z = (g_zoom < 0 ? zoom_def() : g_zoom) + d;
    if (z >= 0 && z < ZOOMS) {
        int n = ft_rows(f, ft.top, g_st, FT_ROWS), at = g_st[ft.sub < n ? ft.sub : n - 1], s0 = ft_step();
        g_zoom = z;
        n = ft_rows(f, ft.top, g_st, FT_ROWS);
        for (ft.sub = 0; ft.sub + 1 < n && g_st[ft.sub + 1] <= at; ) ft.sub++;
        ft.off = ft.off * ft_step() / s0;
        int gap = gap_below(f);
        if (gap > 0) shift(f, -gap);
        vs_stop(&g_vs);
    }
    char m[32];
    snprintf(m, sizeof(m), "Zoom %d%%", ft_px() * 100 / ZOOM_PX[zoom_def()]);
    shell_toast(ctx, m, 0);
}

void ft_tick(app_ctx_t *ctx) {
    int dx, dy, stick;
    if (ft.notext || ft.n <= 0 || ft.size == 0) return;
    if (shell_overlay_modal(ctx)) { vs_stop(&g_vs); return; }   /* the pad belongs to what is on top */
    vs_tick(&g_vs, 0, &dx, &dy, &stick);
    if (dy && scroll(app_font(ctx), dy) != dy) vs_blocked(&g_vs);
}

void fs_text_action(app_ctx_t *ctx, input_action_t act) {
    font_ctx_t *f = app_font(ctx);
    int dir;
    if (ft.notext) {   /* "this doesn't look like text": view anyway, or close */
        if (act == ACT_CONFIRM) { if (load(1) != 0) { close_view(); shell_toast(ctx, "Can't open this file", 1); } }
        else if (act == ACT_BACK) close_view();
        return;
    }
    if (act == ACT_BACK) { close_view(); return; }
    if (ft.n <= 0 || ft.size == 0) return;
    if (act == ACT_UP || act == ACT_DOWN) zoom(ctx, act == ACT_UP ? 1 : -1);
    else if (act == ACT_CTX) {
        vs_stop(&g_vs);
        if (gap_below(f) < 0) go_end(f);
        else ft.top = ft.sub = ft.off = 0;
    } else if (vs_key(&g_vs, act, &dir) == 2 && dir > 0 && gap_below(f) >= 0) shell_toast(ctx, "End of the text", 0);
}

const char *fs_text_hint(void) {
    if (ft.notext) return "[A] View Anyway   [B] Close";
    if (ft.size == 0) return "[B] Back";
    return "[Up/Down] Zoom   [L2/R2] Scroll   [L1/R1] Page   [X] Top/End   [B] Back";
}

const char *fs_text_meta(void) {
    static char m[48];
    if (ft.notext || ft.n <= 0 || ft.size == 0) return NULL;
    snprintf(m, sizeof(m), "Line %d / %d", ft.lno[ft.top], ft.lines);
    return m;
}

int fs_text_modal(void) { return ft.notext; }

void fs_text_render(app_ctx_t *ctx, SDL_Renderer *r) { ft_draw(ctx, r); }
