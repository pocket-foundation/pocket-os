/* SPDX-License-Identifier: AGPL-3.0-only */
/* Keybed kit: keys, focus, rows, toggles, chips, tabs, panels (see core/kb.h). */
#include "core/kb.h"
#include "core/fsx.h"
#include "core/fun.h"
#include "core/moves.h"
#include "core/sfx.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

SDL_Color kb_key_face(const theme_t *th, kb_key_style_t s) {
    if (ui_dots() && s != KEY_DNG && s != KEY_ALPHA) return th->fam_blue;   /* the new look: a key is quiet, cream only when chosen */
    switch (s) {
    case KEY_MOD:  return th->surface_2;
    case KEY_PRI:  return th->accent;
    case KEY_ESC:  return th->esc;
    case KEY_PLAY: return th->play;
    case KEY_DNG:  return th->danger;
    case KEY_INV:  return th->surface_2;
    default:       return th->surface;
    }
}

SDL_Color kb_key_legend(const theme_t *th, kb_key_style_t s) {
    if (ui_dots() && s != KEY_DNG) return th->text;
    switch (s) {
    case KEY_PRI:  return th->accent_fg;
    case KEY_ESC:  return th->esc_fg;
    case KEY_PLAY: return th->play_fg;
    case KEY_DNG:  return th->danger_fg;
    default:       return th->text;
    }
}

/* The focus plate drawn last this frame (row, cell or key): bars, sliders and
 * toggles drawn on it switch to its inks (kb_on_plate()). */
static SDL_Rect g_plate;

/* The bar of colour at a key's left edge (as on a chosen rail row): the chosen
 * key (KEY_INV), and a coloured key's job while the focus plate covers its face. */
static void key_mark(SDL_Renderer *r, int x, int y, int h, SDL_Color c) {
    int bh = h >= 48 ? h - 24 : h - 16, bw = ui_console() ? 6 : 5;
    draw_rrect(r, x + 6, y + (h - bh) / 2, bw, bh, bw / 2, c);
}

/* Focus is a fill, never a stroke: the focused key becomes the inverse plate
 * and its legend flips. A coloured key keeps its job visible as a bar of its
 * colour at its left edge, so focus never reads as "on" or "primary". The
 * chosen key of a set (KEY_INV) is tonal with an accent bar, never the plate. */
SDL_Color kb_key_r(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h,
                   int rad, kb_key_style_t s, int focused) {
    if (!focused || kb_focus_suppressed()) {
        draw_rrect(r, x, y, w, h, rad, kb_key_face(th, s));
        if (s == KEY_INV) key_mark(r, x, y, h, th->accent_ink);
        return kb_key_legend(th, s);
    }
    int in = fun_key_pop(x, y, w, h);   /* console: confirm pop (dip) */
    g_plate = (SDL_Rect){x, y, w, h};
    draw_rrect(r, x + in, y + in, w - 2 * in, h - 2 * in, rad, th->inv_fill);
    if (s != KEY_ALPHA && s != KEY_MOD && (s == KEY_DNG || !ui_dots())) key_mark(r, x + in, y + in, h - 2 * in, s == KEY_INV ? th->accent : kb_key_face(th, s));
    return th->inv_fg;
}

SDL_Color kb_key_muted(const theme_t *th, int focused) {
    return focused && !kb_focus_suppressed() ? th->inv_muted : th->muted;
}

SDL_Color kb_key(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h,
                 kb_key_style_t s, int focused) {
    int rad = KB_R_KEY;
    if (ui_console()) { rad = h * 31 / 100; if (rad > 26) rad = 26; if (rad < KB_R_KEY) rad = KB_R_KEY; }
    return kb_key_r(r, th, x, y, w, h, rad, s, focused);
}

/* Thick line as two triangles (anti-aliased by draw_tri). */
static void draw_line_thick(SDL_Renderer *r, float x0, float y0, float x1, float y1, float t, SDL_Color c) {
    float dx = x1 - x0, dy = y1 - y0, len = SDL_sqrtf(dx * dx + dy * dy);
    if (len <= 0.0f) return;
    float nx = -dy / len * t / 2, ny = dx / len * t / 2;
    draw_tri(r, x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, c);
    draw_tri(r, x0 + nx, y0 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, c);
}

/* Rows and cells focus by inverse fill in both interfaces: draw their text
 * with kb_row_fg() / kb_row_muted(). */
static int row_radius(int h) {
    if (!ui_console()) return KB_R_ROW;
    if (ui_dots()) return h >= 110 ? 20 : 16;
    if (h >= 110) return 30;   /* v5: cells and cards 30, rows 26 */
    int rad = h * 26 / 100;
    return rad < KB_R_ROW ? KB_R_ROW : (rad > 26 ? 26 : rad);
}

void kb_plate_reset(void) { g_plate.w = 0; }
int kb_on_plate(int x, int y, int w, int h) {
    return g_plate.w > 0 && x >= g_plate.x && y >= g_plate.y && x + w <= g_plate.x + g_plate.w && y + h <= g_plate.y + g_plate.h;
}

void kb_focus_row(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h) {
    if (kb_focus_suppressed()) return;
    g_plate = (SDL_Rect){x, y, w, h};
    if (ui_console()) fun_plate(r, th, x, y, w, h, row_radius(h));
    else draw_rrect(r, x, y, w, h, KB_R_ROW, th->inv_fill);
}

SDL_Color kb_armed_row(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h, int focused) {
    return kb_key_r(r, th, x, y, w, h, row_radius(h), KEY_DNG, focused);
}

/* A focused cell with a caption: the whole card is the inverse plate (the
 * picture sits on it, the caption reads in kb_row_fg()). */
void kb_focus_cell(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h) {
    if (kb_focus_suppressed()) return;
    g_plate = (SDL_Rect){x, y, w, h};
    if (ui_console()) fun_plate(r, th, x, y, w, h, 30);
    else draw_rrect(r, x, y, w, h, KB_R_CELL, th->inv_fill);
}

void kb_row(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h, int focused) {
    if (focused && !kb_focus_suppressed()) kb_focus_row(r, th, x, y, w, h);
    else draw_rrect(r, x, y, w, h, row_radius(h), th->surface);
}

int kb_row_focused(int focused) { return focused && !kb_focus_suppressed(); }

SDL_Color kb_row_fg(const theme_t *th, int focused) {
    return kb_row_focused(focused) ? th->inv_fg : th->text;
}

SDL_Color kb_row_muted(const theme_t *th, int focused) {
    return kb_row_focused(focused) ? th->inv_muted : th->muted;
}

theme_t kb_row_theme(const theme_t *th, int focused) {
    theme_t t = *th;
    if (!kb_row_focused(focused)) return t;
    t.text = th->inv_fg; t.muted = th->inv_muted;
    t.accent_ink = t.danger_ink = t.esc_ink = th->inv_fg;
    t.surface = t.focus_fill = t.focus = th->inv_fill;
    t.surface.a = t.focus_fill.a = t.focus.a = 255;
    return t;
}

void kb_selected_row(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h) {
    draw_rrect(r, x, y, w, h, KB_R_ROW, th->focus_fill);
    int bh = h >= 44 ? 32 : h - 12;
    draw_rrect(r, x, y + (h - bh) / 2, 5, bh, 3, th->accent_ink);
}

void kb_toggle(SDL_Renderer *r, const theme_t *th, int x, int y, int on) {
    sfx_toggle_seen(x, y, on);   /* an in-place flip right after A plays toggle_on/off */
    if (ui_console()) {   /* 88 x 50, knob position + a check mark in the knob (Roomy) */
        const ui_metrics_t *m = ui_m();
        int w = m->toggle_w, h = m->toggle_h, k = h - 10, sw = 0;
        float pos = fun_toggle(x, y, on, &sw);   /* v5 bounce: knob overshoots, pill swells mid-way */
        int pl = kb_on_plate(x, y, w, h) && th->inv_fill.r == th->accent.r && th->inv_fill.g == th->accent.g
                 && th->inv_fill.b == th->accent.b;   /* an accent-coloured plate: white pill, accent knob */
        int seat = kb_on_plate(x, y, w, h);   /* off, on the plate: control is as light as the plate itself */
        SDL_Color pill = pl ? th->inv_fg : th->accent, knob = pl ? th->accent : th->accent_fg;
        draw_rrect(r, x - sw, y - sw, w + 2 * sw, h + 2 * sw, h / 2 + sw, on ? pill : seat ? th->inv_muted : th->control);
        int kx = x + 5 + (int)((w - k - 10) * pos + (pos >= 0 ? 0.5f : -0.5f));
        draw_rrect(r, kx, y + 5, k, k, k / 2, on ? knob : seat ? th->inv_fill : th->bg);
        if (on) {   /* check: two strokes as thin quads */
            float cx = kx + k / 2.0f, cy = y + 5 + k / 2.0f, s = k / 40.0f;
            draw_line_thick(r, cx - 10 * s, cy + 1 * s, cx - 3 * s, cy + 8 * s, 3.5f * s, pill);
            draw_line_thick(r, cx - 3 * s, cy + 8 * s, cx + 11 * s, cy - 7 * s, 3.5f * s, pill);
        }
        return;
    }
    draw_rrect(r, x, y, KB_TOGGLE_W, KB_TOGGLE_H, KB_TOGGLE_H / 2, on ? th->accent : th->control);
    draw_rrect(r, x + (on ? 30 : 4), y + 4, 22, 22, 11, on ? th->accent_fg : th->bg);
}

int kb_toggle_w(void) { return ui_console() ? ui_m()->toggle_w : KB_TOGGLE_W; }
int kb_toggle_h(void) { return ui_console() ? ui_m()->toggle_h : KB_TOGGLE_H; }

void kb_led(SDL_Renderer *r, const theme_t *th, int x, int y, int on) {
    sfx_toggle_seen(x, y, on);
    draw_rrect(r, x, y, 30, 16, 8, on ? th->accent : th->control);
    draw_rrect(r, x + (on ? 17 : 3), y + 3, 10, 10, 5, on ? th->accent_fg : th->bg);
}

void kb_marker(SDL_Renderer *r, int x, int y, int size, SDL_Color c) {
    draw_rrect(r, x, y, size, size, size >= 20 ? 7 : 4, c);
}

void kb_play_marker(SDL_Renderer *r, const theme_t *th, int x, int y) {
    draw_rrect(r, x, y, 24, 24, 7, th->play);
    draw_tri(r, x + 8.0f, y + 6.0f, x + 8.0f, y + 18.0f, x + 18.0f, y + 12.0f, th->play_fg);
}

int kb_tabs(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w,
            const char *const *labels, int n, int active, const char *right) {
    const ui_metrics_t *m = ui_m();
    int th_h = m->tabs_h, px = m->tab_px, pad = m->console ? 18 : 16;
    int cx = x, ty = kb_ty(y + th_h / 2, px);
    for (int i = 0; i < n; ++i) {
        int on = (i == active);
        int style = on ? FONT_SEMIBOLD : FONT_MEDIUM;
        int tw = font_measure(f, labels[i], px, style) + 2 * pad;
        if (on) draw_rrect(r, cx, y, tw, th_h, m->console ? 16 : KB_R_KEY, th->surface_2);   /* chosen = tonal, never the plate */
        font_draw(f, r, labels[i], cx + pad, ty, px, style, on ? th->text : th->muted);
        cx += tw + 6;
    }
    if (right && right[0])
        font_draw_tnum_right(f, r, right, x + w, kb_ty(y + th_h / 2, m->meta_px), m->meta_px, FONT_MEDIUM, th->muted);
    return cx;
}

void kb_veil(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h) {
    SDL_BlendMode old;
    mv_sheet_cut();   /* something else is open now: a menu that closed is simply gone */
    SDL_GetRenderDrawBlendMode(r, &old);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    draw_rect(r, x, y, w, h, th->veil);
    SDL_SetRenderDrawBlendMode(r, old);
}

void kb_panel_box(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h) {
    if (ui_console()) {
        int rad = ui_m()->panel_r;
        if (ui_dots()) { draw_rrect(r, x, y, w, h, rad, th->surface_2); return; }
        draw_rrect(r, x, y, w, h, rad, (SDL_Color){18, 20, 30, 255});
        draw_ring(r, x, y, w, h, rad, 2, (SDL_Color){255, 255, 255, 44});
        return;
    }
    draw_rrect_bordered(r, x, y, w, h, ui_m()->panel_r, KB_PANEL_EDGE, th->bg, th->control);
}

void kb_panel(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h) {
    kb_veil(r, th, 0, 0, SCREEN_W, KB_CONTENT_H);
    kb_panel_box(r, th, x, y, w, h);
}

void kb_display(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h) {
    draw_rrect(r, x, y, w, h, KB_R_DISP, th->display_bg);
}

void kb_section_label(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w,
                      const char *left, const char *right) {
    int px = ui_m()->section_px, ty = kb_ty(y + 10, px);
    if (left && left[0]) font_draw(f, r, left, x, ty, px, FONT_MEDIUM, th->muted);
    if (right && right[0]) font_draw_tnum_right(f, r, right, x + w, ty, px, FONT_MEDIUM, th->muted);
}

void kb_lower(char *dst, size_t n, const char *src) {
    if (!dst || n == 0) return;
    size_t i = 0;
    for (; src && src[i] && i + 1 < n; ++i) {
        char c = src[i];
        dst[i] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
    }
    dst[i] = '\0';
}

void kb_copy(char *dst, size_t n, const char *src) { if (n && dst != src) str_copy(dst, n, src ? src : ""); }

void kb_upper(char *dst, size_t n, const char *src) {
    kb_copy(dst, n, src);
    for (; n && *dst; ++dst) if (*dst >= 'a' && *dst <= 'z') *dst = (char)(*dst - 32);
}

static int same_word(const char *a, size_t n, const char *b) {
    size_t i = 0;
    for (; i < n && b[i]; ++i) if ((a[i] | 32) != (b[i] | 32)) return 0;
    return i == n && !b[i];
}

void kb_sentence(char *dst, size_t n, const char *src) {
    static const char *const own[] = {"Wi-Fi", "Bluetooth", "PortMaster", "PocketOS", "USB", "SSH", "SD", "SD1", "SD2", "PDF", "BIOS", "LCD",
                                      "LED", "RGB", "SMB", "FTP", "NAS", "PSP", "UI", "ReplayGain", "MB", "GB", "KB"};
    if (!dst || n == 0) return;
    kb_copy(dst, n, src);
    for (size_t i = 0; dst[i];) {
        size_t e = i, caps = 0, low = 0;
        for (; dst[e] && dst[e] != ' '; ++e) { caps += dst[e] >= 'A' && dst[e] <= 'Z'; low += dst[e] >= 'a' && dst[e] <= 'z'; }
        size_t k = 0;
        for (; k < sizeof(own) / sizeof(own[0]); ++k) if (same_word(dst + i, e - i, own[k])) break;
        if (k < sizeof(own) / sizeof(own[0])) memcpy(dst + i, own[k], e - i);
        else if (low || caps > 4) for (size_t j = i; j < e; ++j) if (dst[j] >= 'A' && dst[j] <= 'Z') dst[j] = (char)(dst[j] | 32);
        i = e;
        while (dst[i] == ' ') ++i;
    }
    if (dst[0] >= 'a' && dst[0] <= 'z') dst[0] = (char)(dst[0] - 32);
}

/* ---- hint keycap chips ---- */

enum { GL_NONE = 0, GL_LR, GL_UD, GL_DPAD, GL_LEFT, GL_RIGHT, GL_UP, GL_DOWN };

static int eq(const char *a, const char *b) { return strcmp(a, b) == 0; }

static void norm_key(const char *key, char *out, size_t n, kb_key_style_t *st, int *glyph) {
    *st = KEY_MOD;
    *glyph = GL_NONE;
    if (eq(key, "A")) { *st = KEY_PRI; snprintf(out, n, ui_swap_ab() ? "B" : "A"); return; }   /* the job keeps its colour, the letter is the printed one */
    if (eq(key, "B") || eq(key, "B/F")) { *st = KEY_ESC; snprintf(out, n, ui_swap_ab() ? "A" : "B"); return; }
    if (eq(key, "X") || eq(key, "Y")) { *st = KEY_ALPHA; snprintf(out, n, "%s", key); return; }
    if (eq(key, "</>") || eq(key, "LR") || eq(key, "L/R") || strstr(key, "Left/Right")) { *glyph = GL_LR; return; }
    if (eq(key, "Up/Down") || eq(key, "Up/Dn") || eq(key, "UD")) { *glyph = GL_UD; return; }
    if (eq(key, "D-Pad") || eq(key, "Arrows") || eq(key, "DPAD")) { *glyph = GL_DPAD; return; }
    if (eq(key, "Left"))  { *glyph = GL_LEFT; return; }
    if (eq(key, "Right")) { *glyph = GL_RIGHT; return; }
    if (eq(key, "Up"))    { *glyph = GL_UP; return; }
    if (eq(key, "Down") || eq(key, "Dn")) { *glyph = GL_DOWN; return; }
    if (eq(key, "F") || eq(key, "MENU")) { snprintf(out, n, "MENU"); return; }
    if (eq(key, "SELECT")) { snprintf(out, n, "SEL"); return; }
    size_t i = 0;
    for (; key[i] && i + 1 < n; ++i) out[i] = key[i] == '/' ? ' ' : key[i];
    out[i] = '\0';
    if (eq(out, "Y B")) { *st = KEY_ALPHA; if (ui_swap_ab()) snprintf(out, n, "Y A"); }
}

static void glyph_tri(SDL_Renderer *r, int cx, int cy, int dir, SDL_Color c) {
    /* 9 px wide x 12 px tall triangle pointing dir (0 left, 1 right, 2 up, 3 down) */
    float x = (float)cx, y = (float)cy;
    switch (dir) {
    case 0: draw_tri(r, x + 4.5f, y - 6, x + 4.5f, y + 6, x - 4.5f, y, c); break;
    case 1: draw_tri(r, x - 4.5f, y - 6, x - 4.5f, y + 6, x + 4.5f, y, c); break;
    case 2: draw_tri(r, x - 6, y + 4.5f, x + 6, y + 4.5f, x, y - 4.5f, c); break;
    default: draw_tri(r, x - 6, y - 4.5f, x + 6, y - 4.5f, x, y + 4.5f, c); break;
    }
}

static int glyph_w(int g) {
    return (g == GL_LR) ? 26 : (g == GL_UD) ? 14 : (g == GL_DPAD) ? 24 : 12;
}

static void draw_glyph(SDL_Renderer *r, int g, int cx, int cy, SDL_Color c) {
    switch (g) {
    case GL_LR:    glyph_tri(r, cx - 7, cy, 0, c); glyph_tri(r, cx + 7, cy, 1, c); break;
    case GL_UD:    glyph_tri(r, cx, cy - 6, 2, c); glyph_tri(r, cx, cy + 6, 3, c); break;
    case GL_DPAD:
        draw_tri(r, cx - 3.5f, cy - 4.0f, cx + 3.5f, cy - 4.0f, (float)cx, cy - 10.0f, c);
        draw_tri(r, cx - 3.5f, cy + 4.0f, cx + 3.5f, cy + 4.0f, (float)cx, cy + 10.0f, c);
        draw_tri(r, cx - 4.0f, cy - 3.5f, cx - 4.0f, cy + 3.5f, cx - 10.0f, (float)cy, c);
        draw_tri(r, cx + 4.0f, cy - 3.5f, cx + 4.0f, cy + 3.5f, cx + 10.0f, (float)cy, c);
        break;
    case GL_LEFT:  glyph_tri(r, cx, cy, 0, c); break;
    case GL_RIGHT: glyph_tri(r, cx, cy, 1, c); break;
    case GL_UP:    glyph_tri(r, cx, cy, 2, c); break;
    case GL_DOWN:  glyph_tri(r, cx, cy, 3, c); break;
    default: break;
    }
}

int kb_keychip(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, const char *key) {
    return kb_keychip_on(r, f, th, x, y, key, -1);
}

int kb_keychip_on(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, const char *key, int on) {
    char lbl[24] = "";
    kb_key_style_t st;
    int glyph;
    norm_key(key ? key : "", lbl, sizeof(lbl), &st, &glyph);
    if ((int)st == on) st = st == KEY_ALPHA ? KEY_MOD : KEY_ALPHA;   /* never the same tone as the key under it */
    const ui_metrics_t *m = ui_m();
    int ch = m->keycap_h, px = m->keycap_px;
    int ks = font_disp(f, FD_KEYCAP, FONT_BOLD), inner = glyph ? glyph_w(glyph) : font_measure_tnum(f, lbl, px, ks);
    int w = inner + (m->console ? 20 : 18);
    if (w < ch) w = ch;
    if (!r) return w;
    /* console: round A / B / X / Y caps (radius = half height), word keys stay pills */
    SDL_Color fg = th->text;
    if (ui_dots()) draw_rrect(r, x, y, w, ch, 12, th->surface_2);   /* all alike and quiet */
    else fg = kb_key_r(r, th, x, y, w, ch, m->console ? 15 : KB_R_CHIP, st, 0);   /* v5 squircle caps */
    if (glyph) draw_glyph(r, glyph, x + w / 2, y + ch / 2, fg);
    else font_draw_tnum(f, r, lbl, x + (w - inner) / 2, kb_ty(y + ch / 2, px), px, ks, fg);
    return w;
}
