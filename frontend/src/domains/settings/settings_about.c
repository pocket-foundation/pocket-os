/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings -> system -> about: which PocketOS this is (version), the device,
 * the build date, the system slot and the card, with the Ko-fi code beside them
 * ("Support PocketOS" shows it large), then "licences": the NOTICE
 * that ships in the image (/usr/share/pocketos/NOTICE, installed by
 * os/package/pocketos-ui) as scrollable text. Everything is read once when the
 * panel opens; nothing polls. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_sys.h"
#include "domains/settings/settings_ctrl.h"
#include "domains/settings/settings_dots.h"
#include "core/dots.h"
#include "core/kb.h"
#include "core/types.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#define AB_MAX_LINES 360
#define AB_LINE      200
#define AB_TEXT      12288

static int  g_view;          /* 0 = facts, 1 = licences, 2 = the Ko-fi code large */
static int  g_sel;           /* facts: 0 = support, 1 = licences */
static int  g_top;           /* licences: first visible line */
static char g_ver[32], g_build[32], g_slot[32], g_card[48];
static char g_text[AB_TEXT];               /* NOTICE, paragraphs joined */
static char g_lines[AB_MAX_LINES][AB_LINE];
static int  g_nlines, g_wrap_w = -1, g_wrap_px = -1;

/* Same source as Home and the system row: /etc/pocketos/version, else the build's. */
static void read_version(void) {
    FILE *fp = fopen("/etc/pocketos/version", "r");
    g_ver[0] = '\0';
    if (fp) { if (fgets(g_ver, sizeof(g_ver), fp)) g_ver[strcspn(g_ver, "\r\n")] = '\0'; fclose(fp); }
    if (!g_ver[0]) snprintf(g_ver, sizeof(g_ver), "%s", POCKETOS_VERSION_FALLBACK);
}

/* Image build date: Buildroot writes /etc/os-release when it builds the rootfs. */
static void read_build(void) {
    struct stat st;
    struct tm tmv;
    if (stat("/etc/os-release", &st) == 0 && localtime_r(&st.st_mtime, &tmv))
        strftime(g_build, sizeof(g_build), "%d %b %Y", &tmv);
    else snprintf(g_build, sizeof(g_build), "Desktop build");
}

/* NOTICE with its hard line breaks undone: a blank line or a "- " item starts
 * a paragraph ('\n'), a line after a short one starts a line; "-----"
 * underlines go. */
static void read_notice(void) {
    static const char *const paths[] = {"/usr/share/pocketos/NOTICE", "../NOTICE", "NOTICE"};
    FILE *fp = NULL;
    for (unsigned i = 0; !fp && i < sizeof(paths) / sizeof(paths[0]); ++i) fp = fopen(paths[i], "r");
    g_text[0] = '\0';
    if (!fp) {
        snprintf(g_text, sizeof(g_text), "The licence notice is not on this system. PocketOS is AGPL-3.0-only; "
                 "the other components keep their own licences (see NOTICE in the source).");
        return;
    }
    char line[256];
    size_t n = 0;
    int para = 1;
    size_t prev = 80;
    while (fgets(line, sizeof(line), fp) && n < sizeof(g_text) - 2) {
        line[strcspn(line, "\r\n")] = '\0';
        char *s = line;
        while (*s == ' ') ++s;
        if (!*s) { para = 1; continue; }
        if (strspn(s, "-") == strlen(s)) continue;
        int item = s[0] == '-' && s[1] == ' ', br = item || prev < 30;   /* after a short line ("PocketOS"): a new line */
        if (n && (para || br)) { g_text[n++] = '\n'; if (para && !item) g_text[n++] = '\n'; }
        else if (n) g_text[n++] = ' ';
        n += (size_t)snprintf(g_text + n, sizeof(g_text) - n, "%s", s);
        if (n >= sizeof(g_text)) n = sizeof(g_text) - 1;
        para = 0;
        prev = strlen(s);
    }
    fclose(fp);
}

/* Word-wrap g_text to width w at px into g_lines (only when the size changed). */
static void wrap(font_ctx_t *f, int w, int px) {
    if (w == g_wrap_w && px == g_wrap_px) return;
    g_wrap_w = w;
    g_wrap_px = px;
    g_nlines = 0;
    const char *s = g_text;
    while (*s && g_nlines < AB_MAX_LINES) {
        if (*s == '\n') { g_lines[g_nlines++][0] = '\0'; ++s; continue; }
        size_t best = 0, i = 0;
        char tmp[AB_LINE];
        while (s[i] && s[i] != '\n' && i < AB_LINE - 1) {
            ++i;
            if (s[i] == ' ' || s[i] == '\n' || !s[i]) {
                memcpy(tmp, s, i);
                tmp[i] = '\0';
                if (font_measure(f, tmp, px, FONT_REGULAR) > w) break;
                best = i;
            }
        }
        if (best == 0) best = i ? i : 1;   /* one long word: cut it */
        memcpy(g_lines[g_nlines], s, best);
        g_lines[g_nlines++][best] = '\0';
        s += best;
        while (*s == ' ') ++s;
        if (*s == '\n') ++s;   /* the break that ended this line */
    }
}

void about_open(void) {
    g_view = g_sel = 0;
    g_top = 0;
    read_version();
    read_build();
    snprintf(g_slot, sizeof(g_slot), "%s", rst_slot_summary());
    snprintf(g_card, sizeof(g_card), "%s", stor_summary());
    if (!g_text[0]) read_notice();
}

static int text_px(void)   { return pn_body_px(); }
static int text_lh(void)   { return pn_line(text_px()); }
static int text_top(void)  { return PNL_LIST_Y; }
static int text_rows(void) { return (PNL_Y + PNL_H - 24 - text_top()) / text_lh(); }

int about_on_action(app_ctx_t *ctx, input_action_t act) {
    (void)ctx;
    if (g_view == 0) {
        if (act == ACT_BACK) return 0;
        if (act == ACT_UP || act == ACT_DOWN) g_sel = act == ACT_DOWN;
        if (act == ACT_CONFIRM) { g_view = g_sel ? 1 : 2; g_top = 0; }
        return 1;
    }
    if (g_view == 2) { if (act == ACT_BACK || act == ACT_CONFIRM) g_view = 0; return 1; }
    if (act == ACT_BACK) { g_view = 0; return 1; }
    int page = text_rows() - 1, max = g_nlines - text_rows();
    if (act == ACT_UP) g_top--;
    else if (act == ACT_DOWN) g_top++;
    else if (act == ACT_LEFT || act == ACT_L1 || act == ACT_L2) g_top -= page;
    else if (act == ACT_RIGHT || act == ACT_R1 || act == ACT_R2) g_top += page;
    if (g_top > max) g_top = max;
    if (g_top < 0) g_top = 0;
    return 1;
}

#define QR_PX 6   /* one square of the small code: a phone reads it from the page too */

static void fact(app_ctx_t *ctx, SDL_Renderer *r, int y, const char *k, const char *v) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int lp = pn_label_px(), vp = pn_value_px(), x = PNL_X + 32, rx = PNL_X + PNL_W - 32 - kofi_qr_size(QR_PX) - 24;
    int kw = font_draw(f, r, k, x, kb_ty(y, lp), lp, FONT_SEMIBOLD, th->text);
    if (!strcmp(k, "PocketOS")) {   /* the OS of the name, as in the logo */
        int os = font_measure(f, "OS", lp, FONT_SEMIBOLD);
        font_draw(f, r, "OS", x + kw - os, kb_ty(y, lp), lp, FONT_SEMIBOLD, th->accent_ink);
    }
    font_draw_ellipsis(f, r, v, x + (ui_console() ? 300 : 240), kb_ty(y, vp), rx - x - (ui_console() ? 300 : 240), vp,
                       FONT_MEDIUM, th->muted);
}

/* The code as large as the page allows, the address beside it. */
static void draw_kofi(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    ctrl_panel(ctx, r, "Support PocketOS", NULL);
    int px = (PNL_H - PNL_HEAD - 28) / kofi_qr_size(1), s = kofi_qr_size(px), x = PNL_X + 32, y = PNL_LIST_Y;
    int tx = x + s + 36, w = PNL_X + PNL_W - 32 - tx, tp = ui_console() ? 34 : 26, bp = pn_body_px(), lh = pn_line(bp);
    kofi_qr(r, x, y, px);
    int ty = y + s / 2 - (tp + 20 + 3 * lh) / 2;
    font_draw_ellipsis(f, r, KOFI_TEXT, tx, ty, w, tp, FONT_BOLD, th->text);
    kb_wrap(r, f, "Scan the code with your phone to support PocketOS. Thank you!", tx, ty + tp + 20, w, bp, lh, 4, FONT_MEDIUM, th->muted);
}

/* The new look: facts and the two pages at the left, the name, the version and the code on a tile at the right. */
static void draw_dots(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const struct { const char *k, *v; } rows[7] = {{"Version", g_ver}, {"Handheld", DEV_NAME}, {"Build", g_build}, {"System slot", g_slot},
                                                   {"Card", g_card}, {"Support PocketOS", NULL}, {"Licences", NULL}};
    int lp = pn_label_px(), vp = pn_value_px(), x = 12, w = 620, h = PNL_ROW_H;
    settings_dots_page(ctx, r, "About", NULL);
    for (int i = 0; i < 7; ++i) {
        int y = PNL_LIST_Y + i * PNL_PITCH, cy = y + h / 2, foc = i == 5 + g_sel, rx = x + w - 18;
        settings_dots_plate(r, th, x, y, w, h, foc);
        int lw = font_draw(f, r, rows[i].k, x + 18, kb_ty(cy, lp), lp, FONT_SEMIBOLD, kb_row_fg(th, foc));
        if (!rows[i].v) { settings_dots_arrow(r, rx, cy, 1, kb_row_fg(th, foc)); continue; }
        int room = w - 36 - lw - 20, vw = font_measure(f, rows[i].v, vp, FONT_MEDIUM);
        if (vw > room) vw = room;
        font_draw_ellipsis(f, r, rows[i].v, rx - vw, kb_ty(cy, vp), vw + 1, vp, FONT_MEDIUM, th->muted);
    }
    int tx = 644, tw = 374, cx = tx + tw / 2, q = 8, qs = kofi_qr_size(q);
    draw_rrect(r, tx, PNL_LIST_Y - 4, tw, KB_CONTENT_H - PNL_LIST_Y - 6, 20, th->surface);
    dots_brand(r, tx + 24, 100, 6, th->text);
    dots_text(r, g_ver, tx + 24, 164, 6, th->muted, DOTS_LEFT);
    kofi_qr(r, cx - qs / 2, 236, q);
    font_draw_center(f, r, KOFI_TEXT, cx, kb_ty(236 + qs + 36, lp), lp, FONT_SEMIBOLD, th->text);
    font_draw_center(f, r, "Scan it with your phone", cx, kb_ty(236 + qs + 36 + lp + 10, vp), vp, FONT_MEDIUM, th->muted);
}

void about_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    if (g_view == 0 && ui_dots()) { draw_dots(ctx, r); return; }
    if (g_view == 0) {
        ctrl_panel(ctx, r, "About", NULL);
        int rows = PNL_Y + PNL_H - 14 - 2 * PNL_PITCH, pitch = (rows - 10 - PNL_LIST_Y) / 5, y = PNL_LIST_Y + pitch / 2;
        kofi_qr(r, PNL_X + PNL_W - 32 - kofi_qr_size(QR_PX), PNL_LIST_Y + 4, QR_PX);
        fact(ctx, r, y, "PocketOS", g_ver);
        fact(ctx, r, y += pitch, "Device", DEV_NAME);
        fact(ctx, r, y += pitch, "Build", g_build);
        fact(ctx, r, y += pitch, "System slot", g_slot);
        fact(ctx, r, y += pitch, "Card", g_card);
        ctrl_row_t lic = {"Licences", "The open-source parts of PocketOS and their licences", NULL, 2, 0, 0};
        ctrl_row_t sup = {"Support PocketOS", KOFI_TEXT, NULL, 2, 0, 0};
        ctrl_row_at(ctx, r, rows, &sup, g_sel == 0);
        ctrl_row_at(ctx, r, rows + PNL_PITCH, &lic, g_sel == 1);
        return;
    }
    if (g_view == 2) { draw_kofi(ctx, r); return; }
    ctrl_panel(ctx, r, "Licences", NULL);
    int x = PNL_X + 32, w = PNL_W - 64 - 20, px = text_px(), lh = text_lh(), rows = text_rows();
    wrap(f, w, px);
    for (int i = 0; i < rows && g_top + i < g_nlines; ++i)
        font_draw_ellipsis(f, r, g_lines[g_top + i], x, text_top() + i * lh, w, px, FONT_REGULAR, th->text);
    if (g_nlines > rows) {   /* position: a thin track at the panel's right edge */
        int tt = text_top(), th_all = rows * lh, bar = th_all * rows / g_nlines;
        int by = tt + (th_all - bar) * g_top / (g_nlines - rows);
        draw_rrect(r, PNL_X + PNL_W - 26, tt, 6, th_all, 3, th->track);
        draw_rrect(r, PNL_X + PNL_W - 26, by, 6, bar, 3, th->muted);
    }
}

const char *about_hint(void) {
    return g_view == 0 ? (g_sel ? "[A] Licences  [B] Back" : "[A] Enlarge the code  [B] Back") : g_view == 2 ? "[B] Back" : "[Up/Down] Scroll  [Left/Right] Page  [B] Back";
}
