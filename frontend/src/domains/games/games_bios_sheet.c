/* SPDX-License-Identifier: AGPL-3.0-only */
/* Console ui "needs a bios" sheet (docs/ux/02-content-and-utility-apps.md §1.1b,
 * user decision 2026-12-13): it only lists what is expected on the card, the
 * bios folder and each file with "found" or "not there yet" (groups where any
 * one file will do say so), and how names must look. B closes it; A starts the
 * game anyway only when the core can run without it (or the file is there but
 * doesn't match). Statuses come from games_bios.c, computed once on open. */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_bios_sheet.h"
#include "core/draw.h"
#include "core/fun.h"
#include "core/kb.h"
#include "core/ui.h"
#include "domains/games/games_bios.h"
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_icons.h"
#include "domains/games/games_look.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define ROWS 14
enum { ROW_FOLDER, ROW_FILE, ROW_LABEL };
static struct { char text[64]; int kind, st, opt; } g_rows[ROWS];   /* opt: an optional group's file */
static int  g_n, g_con, g_zip, g_missing, g_bad, g_launch, g_samples;   /* g_launch: opened by A on a game */
static char g_title[64];

static int ext_in(const char *list, const char *dot) {
    for (const char *p = list; dot && p && *p;) {
        const char *bar = strchr(p, '|');
        size_t len = bar ? (size_t)(bar - p) : strlen(p);
        if (len == strlen(dot) && strncasecmp(p, dot, len) == 0) return 1;
        p = bar ? bar + 1 : NULL;
    }
    return 0;
}

static void add(int kind, const char *text, int st) {
    if (g_n >= ROWS) return;
    snprintf(g_rows[g_n].text, sizeof(g_rows[0].text), "%s", text);
    g_rows[g_n].kind = kind; g_rows[g_n].st = st; g_rows[g_n].opt = 0; ++g_n;
}

void games_bios_sheet_open(int con, const char *rom_path) {
    const game_console_t *c = games_lib_console(con);
    const bios_group_t *gs[8];
    int n = games_bios_groups(c->folder, gs, 8);
    g_n = 0; g_con = con; g_zip = 0; g_missing = 0; g_bad = 0; g_launch = rom_path != NULL; g_samples = 0;
    snprintf(g_title, sizeof(g_title), "%s", c->full_name);
    snprintf(g_title + strlen(g_title), sizeof(g_title) - strlen(g_title), " BIOS");
    /* folder: "sd1/bios/" (the files root's own name, lower case) */
    char dir[440], shown[96];
    games_bios_dir(dir, sizeof(dir));
    struct stat st;
    int found = stat(dir, &st) == 0 && S_ISDIR(st.st_mode);
    char *sl = strrchr(dir, '/');
    if (sl) { *sl = '\0'; const char *b = strrchr(dir, '/'); kb_upper(shown, sizeof(shown), b ? b + 1 : dir); }
    else shown[0] = '\0';
    size_t l = strlen(shown);
    snprintf(shown + l, sizeof(shown) - l, "%sbios/", l ? "/" : "");
    add(ROW_FOLDER, shown, found);
    char rd[400] = "";
    if (rom_path) { snprintf(rd, sizeof(rd), "%s", rom_path); char *s2 = strrchr(rd, '/'); if (s2) *s2 = '\0'; }
    const char *dot = rom_path ? strrchr(rom_path, '.') : NULL;
    for (int i = 0; i < n; ++i) {
        const bios_group_t *g = gs[i];
        if (rom_path && (g->need == BIOS_OPTIONAL || (g->exts && !ext_in(g->exts, dot)))) continue;   /* this game's needs */
        int nf = 0;
        while (nf < BIOS_MAX_FILES && g->files[nf].name) ++nf;
        int folder = nf > 0 && g->files[0].name[strlen(g->files[0].name) - 1] == '/';   /* samples */
        if (folder) { add(ROW_LABEL, "Optional: sound samples", 0); g_samples = 1; }
        else if (!strcmp(g->systems, "pico8")) {   /* a buyer can download several */
            add(ROW_LABEL, "Optional: play in the PICO-8 you bought", 0);
            add(ROW_LABEL, "Save states and Switch game won't work in it", 0);
            add(ROW_LABEL, "Take both files from its Raspberry Pi version", 0);
        }
        else if (g->need == BIOS_OPTIONAL) add(ROW_LABEL, "Optional: the built-in BIOS runs most games", 0);
        else if (g->exts) add(ROW_LABEL, strstr(g->exts, ".fds") ? "Only for .fds files:" : "For CD games:", 0);
        if (g->need == BIOS_ANY && nf > 1) add(ROW_LABEL, "Any one of these:", 0);
        int ok = 0, bad = 0, miss = 0;
        for (int k = 0; k < nf; ++k) {
            int s = games_bios_file_status(g, k, rd[0] ? rd : NULL);
            add(ROW_FILE, g->files[k].name, s);
            if (g_n > 0) g_rows[g_n - 1].opt = g->need == BIOS_OPTIONAL || (!rom_path && g->exts);
            if (strlen(g->files[k].name) > 4 && !strcasecmp(g->files[k].name + strlen(g->files[k].name) - 4, ".zip")) g_zip = 1;
            ok += s == BIOS_OK; bad += s == BIOS_BAD; miss += s == BIOS_MISSING;
        }
        if (!rom_path && g->exts) continue;   /* the system itself is ready without it */
        if (g->need == BIOS_REQUIRED) { g_missing += miss; g_bad += bad; }
        else if (g->need == BIOS_ANY && !ok) { if (bad) ++g_bad; else ++g_missing; }   /* one good file is enough */
    }
    if (g_n == 1) add(ROW_LABEL, "This system needs no BIOS files", 0);
}

/* ---- drawing ---- */

#define PX 112
#define PW 800
#define IW 150
#define IH 190
#define TX (PX + 40 + IW + 32)
#define TW (PW - 80 - IW - 32)
#define RH 56
#define LH 36

typedef struct { const theme_t *th; int con; } ill_t;

/* The system's cartridge, tilted: label mat, notch, white disc with the console icon. */
static void ill_draw(SDL_Renderer *r, void *ud) {
    const ill_t *il = ud;
    const theme_t *th = il->th;
    int pat = glook_pat(il->con), dark = th->bg.r + th->bg.g + th->bg.b < 3 * 90;
    SDL_Color clear = th->bg;
    clear.a = 0;
    glook_mat(r, 0, 0, IW, IH, 22, fun_fam(th, glook_fam(il->con))->deep, pat,
              glook_pat_ink(th, pat == GPAT_DOTS ? 10 : 7), clear);
    SDL_Rect notch = {IW / 2 - 27, 0, 54, 12};
    SDL_RenderSetClipRect(r, &notch);
    draw_rrect(r, IW / 2 - 27, -12, 54, 24, 8, th->bg);
    SDL_RenderSetClipRect(r, NULL);
    draw_rrect(r, 34, 62, 82, 82, 41, dark ? th->text : th->surface);
    games_icon_draw_box(r, games_icon_for_con(il->con), 64, 44, 43, 81, dark ? th->bg : th->text);
}

static int tag_w(font_ctx_t *f, const char *t) { return font_measure(f, t, ui_px(20), FONT_BOLD) + 24; }

/* The new look: a page of its own, a tick for what is there and a plus for what is not. */
static void dots(const dk_t *k) {
    const theme_t *th = k->th;
    int h = ui_px(56), lh = ui_px(38), px = ui_px(21), gp = ui_px(19), tot = 0, y = 86;
    gd_page(k);
    dk_head(k, "BIOS files", games_lib_console(g_con)->full_name);
    dk_tile(k, (SDL_Rect){6, 78, 1012, 620});
    y += 10 + dk_text(k, !g_launch ? "Expected on the card" : g_missing ? "This game can't start without them" : g_bad ? "Found, but not a known copy" : "Expected on the card", 34, 96, 950, 24, 1, FONT_SEMIBOLD, th->text) + 14;
    for (int i = 0; i < g_n; ++i) tot += g_rows[i].kind == ROW_LABEL ? lh : h;
    int room = DK_BOT - 6 - 14 - gp - 14 - y;
    if (tot > room) { h = h * room / tot; lh = lh * room / tot; }
    for (int i = 0; i < g_n; ++i) {
        int kind = g_rows[i].kind, st = g_rows[i].st, cy = y + (kind == ROW_LABEL ? lh : h) / 2;
        y += kind == ROW_LABEL ? lh : h;
        if (kind == ROW_LABEL) { font_draw_ellipsis(k->f, k->r, g_rows[i].text, 34, kb_ty(cy + 4, gp), 950, gp, FONT_SEMIBOLD, th->muted); continue; }
        int ok = kind == ROW_FOLDER ? st : st == BIOS_OK, opt = kind == ROW_FILE && g_rows[i].opt && st == BIOS_MISSING;
        const char *tag = kind == ROW_FOLDER ? (st ? "Folder found" : "Not there yet") : ok ? "Found" : st == BIOS_BAD ? "Doesn't match" : opt ? "Not added" : "Not there yet";
        if (ok) dots_pic(k->r, "tick", 52, cy, 2.6f, th->text, DOTS_CENTER);
        else if (!opt) gd_plus(k, 52, cy, 2.6f, th->text);
        gd_right(k, tag, 990, cy, gp, ok || opt ? FONT_MEDIUM : FONT_SEMIBOLD, ok || opt ? th->muted : th->text);
        int w = 990 - font_measure(k->f, tag, gp, FONT_SEMIBOLD) - 20 - 84, fp = px;   /* a name to copy exactly: smaller before it is cut */
        while (fp > 16 && font_measure(k->f, g_rows[i].text, fp, FONT_MONO) > w) --fp;
        font_draw_ellipsis(k->f, k->r, g_rows[i].text, 84, kb_ty(cy, fp), w, fp, FONT_MONO, opt ? th->muted : th->text);
        if (i < g_n - 1 && g_rows[i + 1].kind != ROW_LABEL) dots_line(k->r, 84, y, 906, th->track);
    }
    font_draw_ellipsis(k->f, k->r, g_samples ? "For a few classic games, zip stays zipped" : g_zip ? "Names must match exactly, zip stays zipped" : "Names must match exactly",
                       34, kb_ty(DK_BOT - 6 - 14 - gp / 2, gp), 950, gp, FONT_MEDIUM, th->muted);
}

void games_bios_sheet_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th) {
    if (ui_dots()) { dots(&(dk_t){r, f, th}); return; }
    int tpx = ui_px(28), spx = ui_px(20), npx = ui_px(22), gpx = ui_px(20), body = 0;
    for (int i = 0; i < g_n; ++i) body += g_rows[i].kind == ROW_LABEL ? LH : RH;
    int text_h = tpx + 10 + spx + 14 + 12 + body + 14 + gpx + 6;
    int ph = 36 + (text_h > IH ? text_h : IH) + 32, top = ui_content_top(), bot = ui_content_bot();
    int py = 150;
    if (py + ph > bot - 16) py = bot - 16 - ph;
    if (py < top + 12) py = top + 12;
    kb_veil(r, th, 0, 0, SCREEN_W, KB_CONTENT_H);
    draw_rrect_bordered(r, PX, py, PW, ph, 32, 2, th->bg, th->control);
    ill_t il = {th, g_con};
    Uint32 id = 0xb105u ^ ((Uint32)g_con << 16) ^ ((Uint32)th->bg.r << 8) ^ th->text.r;
    glook_tilted(r, id, IW, IH, -5.0f, PX + 40 + IW / 2, py + 36 + IH / 2, fun_fam(th, glook_fam(g_con))->deep, ill_draw,
                 &il);
    const char *stk = g_missing ? "Needs a BIOS" : g_bad ? "Doesn't match" : NULL;
    if (stk) glook_sticker(r, f, PX + 40 + IW + 14, py + 36 - 12, stk, gpx, th->play, th->play_fg, 0, 8);

    int y = py + 36;
    font_draw_ellipsis(f, r, g_title, TX, y, TW, tpx, FONT_BOLD, th->text);
    y += tpx + 10;
    const char *sub = !g_launch ? "Expected on the card:" : g_missing ? "This game can't start without:"
                    : g_bad ? "Found, but not a known copy:" : "Expected on the card:";
    font_draw(f, r, sub, TX, y, spx, FONT_SEMIBOLD, th->muted);
    y += spx + 14;
    draw_rrect(r, TX, y, TW, body + 12, 20, th->surface);
    y += 6;
    SDL_Color chip = fun_fam(th, FAM_YELLOW)->deep;
    for (int i = 0; i < g_n; ++i) {
        int k = g_rows[i].kind, h = k == ROW_LABEL ? LH : RH, cy = y + h / 2, x = TX + (k == ROW_FOLDER ? 20 : 56);
        if (k == ROW_LABEL) {
            font_draw_ellipsis(f, r, g_rows[i].text, x, kb_ty(cy + 2, gpx), TW - 76, gpx, FONT_SEMIBOLD, th->muted);
            y += h;
            continue;
        }
        size_t tl = strlen(g_rows[i].text);
        int dir = k == ROW_FOLDER || (tl && g_rows[i].text[tl - 1] == '/');   /* the samples folder is a file row */
        games_icon_draw(r, dir ? GICON_FOLDER : GICON_FILE, 26, x, cy - 13, th->text);
        int opt_miss = k == ROW_FILE && g_rows[i].opt && g_rows[i].st == BIOS_MISSING;   /* nothing wrong: muted (GM-21) */
        const char *tag = k == ROW_FOLDER ? (g_rows[i].st ? "Folder found" : "Not there yet")
                        : g_rows[i].st == BIOS_OK ? "Found" : g_rows[i].st == BIOS_BAD ? "Doesn't match"
                        : opt_miss ? "Not added" : "Not there yet";
        int ok = k == ROW_FOLDER ? g_rows[i].st : g_rows[i].st == BIOS_OK, tw = tag_w(f, tag), rx = TX + TW - 20;
        if (ok) font_draw_right(f, r, tag, rx, kb_ty(cy, gpx), gpx, FONT_BOLD, th->esc_ink);
        else if (opt_miss) font_draw_right(f, r, tag, rx, kb_ty(cy, gpx), gpx, FONT_BOLD, th->muted);
        else {
            draw_rrect(r, rx - tw, cy - (gpx + 12) / 2, tw, gpx + 12, 10, chip);
            font_draw_center(f, r, tag, rx - tw / 2, kb_ty(cy, gpx), gpx, FONT_BOLD, th->text);
        }
        int room = rx - tw - 16 - (x + 40), fpx = npx;   /* a name to copy exactly: smaller before it is cut */
        while (fpx > 16 && font_measure(f, g_rows[i].text, fpx, FONT_BOLD) > room) --fpx;
        font_draw_ellipsis(f, r, g_rows[i].text, x + 40, kb_ty(cy, fpx), room, fpx, FONT_BOLD, th->text);
        y += h;
    }
    y += 6 + 14;
    const char *note = g_samples ? "For a few classic games \xC2\xB7 zip stays zipped"
                     : g_zip ? "Names must match exactly \xC2\xB7 zip stays zipped" : "Names must match exactly";
    font_draw_ellipsis(f, r, note, TX, y, TW, gpx, FONT_SEMIBOLD, th->muted);
}
