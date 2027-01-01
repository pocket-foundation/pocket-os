/* SPDX-License-Identifier: AGPL-3.0-only */
/* On-screen keyboard (core/osk.h). Moved from settings_osk.c so games may use it. */
#define _POSIX_C_SOURCE 200809L
#include "core/osk_priv.h"
#include "core/kb.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

#define PX 112
#define PY 96
#define PW 800
#define PH 556
#define GRID_Y (PY + 144)
#define FUNC_Y (PY + 456)
#define BULLET "\xE2\x80\xA2"

enum { L_LOWER = 0, L_SHIFT, L_SYM };
enum { F_SHIFT = 0, F_LAYER, F_SPACE, F_DELETE, F_SHOW, F_JOIN };

static const char *const k_rows[3][3] = {
    {"qwertyuiop", "asdfghjkl-", "zxcvbnm._@"},
    {"QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM._@"},
    {"!\"#$%&'()*", "+,/:;<=>?[", "\\]^`{|}~-_"},
};

static char g_text[96];
static char g_title[96], g_place[64], g_submit[16], g_short[80], g_hint[112];
static char g_msg[96];
static int g_msg_err, g_password, g_allow_empty, g_maxlen, g_minlen, g_shift, g_sym, g_reveal;
static int g_r = 1, g_c = 0;        /* rows 0..3 grid, 4 = function row */
static Uint32 g_last_typed;
static int g_page;                  /* drawn as a page in this frame (new look) */

static int nfunc(void) { return g_password ? 6 : 5; }
static int func_id(int k) { return (!g_password && k >= F_SHOW) ? F_JOIN : k; }   /* plain text has no show key */
static int func_pitch(void) { return g_password ? 125 : 150; }

char osk_char(int row, int col) {
    if (row == 0) return "1234567890"[col];
    return k_rows[g_sym ? L_SYM : (g_shift ? L_SHIFT : L_LOWER)][row - 1][col];
}

void osk_wipe(void) {
    volatile char *v = g_text;
    for (size_t i = 0; i < sizeof(g_text); ++i) v[i] = 0;
}

void osk_reset(void) { osk_wipe(); g_reveal = 0; }

void osk_open_cfg(const osk_cfg_t *c, const char *initial, const char *msg, int msg_err) {
    g_password = c->password;
    g_allow_empty = c->allow_empty;
    g_maxlen = c->maxlen > 0 && c->maxlen < (int)sizeof(g_text) ? c->maxlen : (int)sizeof(g_text) - 1;
    g_minlen = c->minlen > 0 ? c->minlen : 1;
    snprintf(g_title, sizeof(g_title), "%s", c->title ? c->title : "");
    snprintf(g_place, sizeof(g_place), "%s", c->placeholder ? c->placeholder : "");
    snprintf(g_submit, sizeof(g_submit), "%s", c->submit ? c->submit : "Done");
    snprintf(g_short, sizeof(g_short), "%s", c->short_msg ? c->short_msg : "");
    snprintf(g_hint, sizeof(g_hint), "[A] type  [X] delete  [Y] shift  [L1 R1] symbols  [START] %s  [B] cancel", g_submit);
    if (ui_dots()) snprintf(g_hint, sizeof(g_hint), "[A] Type  [B] Cancel");   /* the keys name their buttons */
    snprintf(g_text, sizeof(g_text), "%.*s", g_maxlen, initial ? initial : "");
    snprintf(g_msg, sizeof(g_msg), "%s", msg ? msg : "");
    g_msg_err = msg_err;
    g_shift = g_sym = 0;
    g_r = 1; g_c = 0;   /* opening focus: q */
    g_last_typed = 0;
}

const char *osk_text(void) { return g_text; }

void osk_set_msg(const char *msg, int msg_err) {
    snprintf(g_msg, sizeof(g_msg), "%s", msg ? msg : "");
    g_msg_err = msg_err;
}

static void type_char(char ch) {
    size_t n = strlen(g_text);
    if ((int)n >= g_maxlen) return;
    g_text[n] = ch;
    g_text[n + 1] = '\0';
    g_last_typed = SDL_GetTicks();
}

static void del_char(void) {   /* one code point: a prefilled CJK name loses whole characters */
    size_t n = strlen(g_text);
    while (n > 1 && ((unsigned char)g_text[n - 1] & 0xC0) == 0x80) --n;
    if (n) g_text[n - 1] = '\0';
    g_last_typed = 0;
}

static osk_event_t submit(void) {
    int n = (int)strlen(g_text);
    if ((n == 0 && g_allow_empty) || n >= g_minlen) return OSK_SUBMIT;
    if (g_short[0]) { snprintf(g_msg, sizeof(g_msg), "%s", g_short); g_msg_err = 0; }
    return OSK_NONE;
}

/* Column mapping between the 10-key grid and the wider function keys. */
static int grid_to_func(int c) {
    int k = (c * 75 + 35 - 60 + func_pitch() / 2) / func_pitch();
    return k < 0 ? 0 : (k >= nfunc() ? nfunc() - 1 : k);
}
static int func_to_grid(int k) {
    int c = (k * func_pitch() + 60 - 35 + 37) / 75;
    return c < 0 ? 0 : (c > 9 ? 9 : c);
}

/* New look: letters at the left, the other keys in a column at the right (columns 10 and 11). */
int osk_side_n(int row) { return row == 1 || (row == 2 && g_password) ? 2 : 1; }
static int side_id(int row, int k) {
    static const int id[4][2] = {{F_SPACE, F_SPACE}, {F_SHIFT, F_DELETE}, {F_LAYER, F_SHOW}, {F_JOIN, F_JOIN}};
    return id[row][k];
}
const char *osk_side(int row, int k, const char **button) {
    static const char *const key[] = {[F_SHIFT] = "Y", [F_LAYER] = "L1", [F_SPACE] = "", [F_DELETE] = "X", [F_SHOW] = "", [F_JOIN] = "START"};
    int id = side_id(row, k);
    *button = key[id];
    return id == F_SHIFT ? "Capital" : id == F_LAYER ? (g_sym ? "Letters" : "Symbols") : id == F_SPACE ? "Space"
         : id == F_DELETE ? "Delete" : id == F_SHOW ? (g_reveal ? "Hide" : "Show") : g_submit;
}
void osk_view(osk_view_t *v) {
    *v = (osk_view_t){g_title, g_place, g_submit, g_msg, g_msg_err, g_password, g_shift, g_sym, g_reveal, g_r, g_c};
}
void osk_frame_begin(void) { g_page = 0; }
int osk_is_page(void) { return g_page; }

static osk_event_t press(int id) {
    switch (id) {
    case F_SHIFT:  g_shift = !g_shift; break;
    case F_LAYER:  g_sym = !g_sym; break;
    case F_SPACE:  type_char(' '); break;
    case F_DELETE: del_char(); break;
    case F_SHOW:   g_reveal = !g_reveal; break;
    case F_JOIN:   return submit();
    }
    return OSK_NONE;
}

osk_event_t osk_action(input_action_t act) {
    if (ui_dots()) {
        int n = 10 + osk_side_n(g_r);
        if (act == ACT_LEFT || act == ACT_RIGHT) { g_c = (g_c + (act == ACT_LEFT ? n - 1 : 1)) % n; return OSK_NONE; }
        if (act == ACT_UP || act == ACT_DOWN) {
            g_r = (g_r + (act == ACT_UP ? 3 : 1)) % 4;
            if (g_c >= 10 + osk_side_n(g_r)) g_c = 9 + osk_side_n(g_r);
            return OSK_NONE;
        }
        if (act == ACT_CONFIRM && g_c >= 10) return press(side_id(g_r, g_c - 10));
    }
    int cols = (g_r == 4) ? nfunc() : 10;
    switch (act) {
    case ACT_BACK: return OSK_CANCEL;
    case ACT_LEFT:  g_c = (g_c + cols - 1) % cols; return OSK_NONE;
    case ACT_RIGHT: g_c = (g_c + 1) % cols; return OSK_NONE;
    case ACT_UP: case ACT_DOWN: {
        int nr = (g_r + (act == ACT_UP ? 4 : 1)) % 5;
        if (nr == 4 && g_r != 4) g_c = grid_to_func(g_c);
        else if (g_r == 4 && nr != 4) g_c = func_to_grid(g_c);
        g_r = nr;
        return OSK_NONE;
    }
    case ACT_CTX: del_char(); return OSK_NONE;
    case ACT_SEC: g_shift = !g_shift; return OSK_NONE;
    case ACT_L1: case ACT_R1: g_sym = !g_sym; return OSK_NONE;
    case ACT_START: return submit();
    case ACT_CONFIRM: break;
    default: return OSK_NONE;
    }
    if (g_r < 4) { type_char(osk_char(g_r, g_c)); return OSK_NONE; }
    return press(func_id(g_c));
}

const char *osk_hint(void) { return g_hint; }

/* Masked (or plain) field text; keeps the end visible when it overflows. */
void osk_shown(font_ctx_t *f, char *out, size_t cap, int avail, int px) {
    size_t n = strlen(g_text), o = 0;
    int show_last = g_last_typed && SDL_GetTicks() - g_last_typed < 1500u;
    for (size_t i = 0; i < n && o + 4 < cap; ++i) {
        if (!g_password || g_reveal || (show_last && i == n - 1)) out[o++] = g_text[i];
        else { memcpy(out + o, BULLET, 3); o += 3; }
    }
    out[o] = '\0';
    char *p = out;
    while (*p && font_measure(f, p, px, FONT_MEDIUM) > avail) {
        ++p;
        while ((*p & 0xC0) == 0x80) ++p;   /* UTF-8 continuation */
    }
    if (p != out) memmove(out, p, strlen(p) + 1);
}

static void key(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, int w, const char *label, int px,
                kb_key_style_t st, int foc) {
    SDL_Color fg = kb_key_r(r, app_theme(ctx), x, y, w, 68, KB_R_KEY, st, foc);
    font_draw_center(app_font(ctx), r, label, x + w / 2, kb_ty(y + 34, px), px, FONT_SEMIBOLD, fg);
}

/* Console ui: the full-width panel under the top band, 72 px keys on a 90 px
 * pitch, 28 px legends; same rows, columns and input as modern ui. Focused
 * keys draw last so their 5 px ring stays whole. */
static void con_key(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, int w, int h, const char *label, int px,
                    kb_key_style_t st, int foc) {
    SDL_Color fg = kb_key_r(r, app_theme(ctx), x, y, w, h, 16, st, foc);
    font_draw_center(app_font(ctx), r, label, x + w / 2, kb_ty(y + h / 2, px), px, FONT_SEMIBOLD, fg);
}

static const char *func_label(int id) {
    return id == F_SHIFT ? "Shift" : id == F_LAYER ? (g_sym ? "abc" : "#+=") : id == F_SPACE ? "Space"
         : id == F_DELETE ? "Delete" : id == F_SHOW ? (g_reveal ? "Hide" : "Show") : g_submit;
}

static void con_draw(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    const ui_metrics_t *m = ui_m();
    font_ctx_t *f = app_font(ctx);
    const int px = 36, py = ui_content_top() + 8, pw = SCREEN_W - 2 * px, ph = ui_content_bot() - 8 - py;
    const int x0 = px + 24, iw = pw - 48, kh = 70, pitch_y = kh + 12;
    kb_panel(r, th, px, py, pw, ph);
    font_draw_ellipsis(f, r, g_title, x0, kb_ty(py + 40, m->heading_px), iw, m->heading_px, FONT_SEMIBOLD, th->text);
    int fy = py + 70, fh = 68, tpx = m->primary_px;
    kb_key_r(r, th, x0, fy, iw, fh, 18, KEY_ALPHA, 0);
    char shown[384], cnt[8];
    snprintf(cnt, sizeof(cnt), "%d", (int)strlen(g_text));
    int cw = font_draw_tnum_right(f, r, cnt, x0 + iw - 22, kb_ty(fy + fh / 2, m->meta_px), m->meta_px, FONT_MEDIUM, th->muted);
    int avail = iw - 44 - cw - 22;
    if (g_text[0]) {
        osk_shown(f, shown, sizeof(shown), avail, tpx);
        font_draw(f, r, shown, x0 + 22, kb_ty(fy + fh / 2, tpx), tpx, FONT_MEDIUM, th->text);
    } else {
        font_draw_ellipsis(f, r, g_place, x0 + 22, kb_ty(fy + fh / 2, tpx), avail, tpx, FONT_MEDIUM, th->muted);
    }
    if (g_msg[0])
        font_draw_ellipsis(f, r, g_msg, x0 + 4, kb_ty(fy + fh + 22, m->meta_px), iw - 8, m->meta_px, FONT_MEDIUM,
                           g_msg_err ? th->danger_ink : th->muted);
    int gy = fy + fh + 44, kp = (iw + 10) / 10, kw = kp - 10;
    for (int pass = 0; pass < 2; ++pass)
        for (int row = 0; row < 4; ++row)
            for (int col = 0; col < 10; ++col) {
                int foc = g_r == row && g_c == col;
                if (foc != pass) continue;
                char lbl[2] = {osk_char(row, col), 0};
                con_key(ctx, r, x0 + col * kp, gy + row * pitch_y, kw, kh, lbl, ui_px(28), KEY_ALPHA, foc);
            }
    int n = nfunc(), fp = (iw + 10) / n, fw = fp - 10, ky = gy + 4 * pitch_y;
    for (int pass = 0; pass < 2; ++pass)
        for (int k = 0; k < n; ++k) {
            int foc = g_r == 4 && g_c == k, id = func_id(k), x = x0 + k * fp;
            if (foc != pass) continue;
            con_key(ctx, r, x, ky, fw, kh, func_label(id), m->secondary_px, id == F_JOIN ? KEY_PRI : KEY_MOD, foc);
            if (id == F_SHIFT && g_shift) kb_check(r, x + fw - 24, ky + 20, 22, th->accent_ink);
        }
}

void osk_draw(app_ctx_t *ctx, SDL_Renderer *r) {
    if (ui_dots()) { g_page = 1; osk_dots_draw(ctx, r); return; }
    if (ui_console()) { con_draw(ctx, r); return; }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    kb_panel(r, th, PX, PY, PW, PH);
    char shown[384], cnt[8];
    font_draw_ellipsis(f, r, g_title, PX + 28, kb_ty(PY + 36, 24), PW - 56, 24, FONT_SEMIBOLD, th->text);
    kb_key_r(r, th, PX + 28, PY + 66, 744, 52, KB_R_KEY, KEY_ALPHA, 0);
    snprintf(cnt, sizeof(cnt), "%d", (int)strlen(g_text));
    int cw = font_draw_tnum_right(f, r, cnt, PX + 28 + 744 - 18, kb_ty(PY + 92, 16), 16, FONT_MEDIUM, th->muted);
    int avail = 744 - 36 - cw - 18;
    if (g_text[0]) {
        osk_shown(f, shown, sizeof(shown), avail, 22);
        font_draw(f, r, shown, PX + 46, kb_ty(PY + 92, 22), 22, FONT_MEDIUM, th->text);
    } else {
        font_draw_ellipsis(f, r, g_place, PX + 46, kb_ty(PY + 92, 22), avail, 22, FONT_MEDIUM, th->muted);
    }
    if (g_msg[0])
        font_draw_ellipsis(f, r, g_msg, PX + 28, kb_ty(PY + 130, 18), PW - 56, 18, FONT_MEDIUM,
                           g_msg_err ? th->danger_ink : th->muted);
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 10; ++col) {
            char lbl[2] = {osk_char(row, col), 0};
            key(ctx, r, PX + 28 + col * 75, GRID_Y + row * 78, 70, lbl, 22, KEY_ALPHA, g_r == row && g_c == col);
        }
    int fw = g_password ? 120 : 145;
    for (int k = 0; k < nfunc(); ++k) {
        int id = func_id(k), x = PX + 28 + k * func_pitch();
        const char *lbl = id == F_SHIFT ? "Shift" : id == F_LAYER ? (g_sym ? "abc" : "#+=")
                        : id == F_SPACE ? "Space" : id == F_DELETE ? "Delete"
                        : id == F_SHOW ? (g_reveal ? "Hide" : "Show") : g_submit;
        key(ctx, r, x, FUNC_Y, fw, lbl, 18, id == F_JOIN ? KEY_PRI : KEY_MOD, g_r == 4 && g_c == k);
        if (id == F_SHIFT) kb_led(r, th, x + fw - 38, FUNC_Y + 8, g_shift);
    }
}
