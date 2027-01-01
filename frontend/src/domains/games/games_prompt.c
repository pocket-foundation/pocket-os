/* SPDX-License-Identifier: AGPL-3.0-only */
#include "domains/games/games_prompt.h"
#include "domains/games/games_bios.h"
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_bios_sheet.h"
#include "domains/games/games_library.h"
#include "domains/games/games_state.h"
#include "core/kb.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

#define INFO_ROWS 12

static int  g_open, g_status, g_hle, g_btn, g_con, g_bcon;   /* g_bcon: system of the launch sheet */
static char g_files[160];
static struct { const char *name; int st, need; const char *section; } g_rows[INFO_ROWS];
static int  g_nrows;

void games_prompt_close(void) { g_open = PROMPT_NONE; games_state_thumbs_free(); }

int  games_prompt_open(void) { return g_open; }

void games_prompt_bios(int status, const char *files, int hle, int con, const char *rom_path) {
    g_open = PROMPT_BIOS; g_status = status; g_hle = hle; g_btn = 0; g_bcon = con;
    snprintf(g_files, sizeof(g_files), "%s", files ? files : "");
    if (ui_console()) games_bios_sheet_open(con, rom_path);   /* the sheet lists what is expected */
}

void games_prompt_resume(void) { g_open = PROMPT_RESUME; g_btn = 0; }

static const char *section_of(const bios_group_t *g) {
    if (g->need == BIOS_OPTIONAL) return "Optional";
    if (g->exts) return strstr(g->exts, ".fds") ? "Needed for .fds disks" : "Needed for CD games";
    return g->need == BIOS_ANY ? "Needed \xC2\xB7 one of these" : "Needed";
}

/* Statuses are computed once here (stat + cached MD5), never per frame. */
void games_prompt_bios_info(int con) {
    const bios_group_t *gs[8];
    int n = games_bios_groups(games_lib_console(con)->folder, gs, 8);
    g_open = PROMPT_BIOS_INFO; g_con = con; g_nrows = 0;
    char rd[400] = "";
    int cnt = 0;
    const game_rom_t *roms = games_lib_roms(con, &cnt);
    if (cnt > 0) { snprintf(rd, sizeof(rd), "%s", roms[0].path); char *sl = strrchr(rd, '/'); if (sl) *sl = '\0'; }
    for (int i = 0; i < n; ++i)
        for (int k = 0; k < BIOS_MAX_FILES && gs[i]->files[k].name && g_nrows < INFO_ROWS; ++k) {
            g_rows[g_nrows].name = gs[i]->files[k].name;
            g_rows[g_nrows].st = games_bios_file_status(gs[i], k, rd);
            g_rows[g_nrows].need = gs[i]->need;
            g_rows[g_nrows].section = k == 0 ? section_of(gs[i]) : NULL;
            ++g_nrows;
        }
    games_bios_scan(con);   /* the badge follows what the sheet shows */
    if (ui_console()) games_bios_sheet_open(con, NULL);
}

int games_prompt_on_action(input_action_t act) {
    if (ui_console() && (g_open == PROMPT_BIOS || g_open == PROMPT_BIOS_INFO)) {   /* B closes; A only "anyway" */
        int anyway = g_open == PROMPT_BIOS && (g_hle || g_status == BIOS_BAD);
        if (act == ACT_BACK || (act == ACT_CONFIRM && anyway)) {
            g_open = PROMPT_NONE;
            if (act == ACT_BACK) return PR_CANCEL;
            if (g_status == BIOS_BAD) games_bios_accept_bad(g_bcon);   /* not asked again this session */
            return PR_LAUNCH;
        }
        return PR_STAY;
    }
    if (g_open == PROMPT_BIOS_INFO) {
        if (act == ACT_BACK || act == ACT_CONFIRM || act == ACT_SEC) { g_open = PROMPT_NONE; return PR_CANCEL; }
        return PR_STAY;
    }
    if (g_open == PROMPT_RESUME) {
        if (games_state_busy()) return PR_STAY;   /* loading: wait for it */
        if (act == ACT_LEFT || act == ACT_RIGHT) { g_btn = !g_btn; return PR_STAY; }
        if (act == ACT_BACK) { g_open = PROMPT_NONE; return PR_CANCEL; }   /* B: don't play (D5) */
        if (act == ACT_CONFIRM) return g_btn ? PR_FRESH : PR_CONTINUE;
        return PR_STAY;
    }
    int two = g_hle || g_status == BIOS_BAD;
    if (two && (act == ACT_LEFT || act == ACT_RIGHT)) { g_btn = !g_btn; return PR_STAY; }
    if (act == ACT_BACK) { g_open = PROMPT_NONE; return PR_CANCEL; }
    if (act == ACT_CONFIRM) {
        g_open = PROMPT_NONE;
        if (!(two && g_btn)) return PR_CANCEL;
        if (g_status == BIOS_BAD) games_bios_accept_bad(g_bcon);   /* not asked again this session */
        return PR_LAUNCH;
    }
    return PR_STAY;
}

/* Right-aligned keys (56 px modern, 84 px console); focus = index of the focused key. */
static void keys(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int rx, int y, const char *const *lbl,
                 const kb_key_style_t *st, int n, int focus) {
    int x = rx, con = ui_console(), kh = con ? ui_m()->key_h : 56, kp = con ? ui_m()->key_px : 20;
    for (int i = n - 1; i >= 0; --i) {
        int w = font_measure(f, lbl[i], kp, FONT_SEMIBOLD) + (con ? 72 : 56);
        x -= w;
        SDL_Color lg = kb_key(r, th, x, y, w, kh, st[i], i == focus);
        font_draw_center(f, r, lbl[i], x + w / 2, kb_ty(y + kh / 2, kp), kp, FONT_SEMIBOLD, lg);
        x -= con ? 20 : 16;
    }
}

static void games_prompt_render_big(SDL_Renderer *r, font_ctx_t *f, const theme_t *th);

static void render_bios(SDL_Renderer *r, font_ctx_t *f, const theme_t *th) {
    const int PX = 192, PW = 640, PH = 330, py = (KB_CONTENT_H - PH) / 2;
    kb_panel(r, th, PX, py, PW, PH);
    int bad = g_status == BIOS_BAD;
    font_draw(f, r, bad ? "BIOS file doesn't match" : "BIOS file missing", PX + 32, kb_ty(py + 44, 26), 26, FONT_SEMIBOLD, th->text);
    char body[320];
    if (bad) snprintf(body, sizeof(body), "%s is not a known copy, so the game may not work. A known good copy goes in the BIOS folder on the card.", g_files);
    else snprintf(body, sizeof(body), "This game needs %s. Put it in the BIOS folder on the card.", g_files);
    font_draw_wrapped(f, r, body, PX + 32, py + 84, PW - 64, 20, 30, FONT_REGULAR, th->text);
    font_draw(f, r, "Folder: SD1/bios", PX + 32, py + 206, 16, FONT_REGULAR, th->muted);
    if (g_hle || bad) {
        const char *l[2] = {"Back", "Launch anyway"};
        const kb_key_style_t s[2] = {KEY_ESC, KEY_ALPHA};
        keys(r, f, th, PX + PW - 32, py + PH - 88, l, s, 2, g_btn);
    } else {
        const char *l[1] = {"Ok"};
        const kb_key_style_t s[1] = {KEY_PRI};
        keys(r, f, th, PX + PW - 32, py + PH - 88, l, s, 1, 0);
    }
}

static void render_resume(SDL_Renderer *r, font_ctx_t *f, const theme_t *th) {
    const int PX = 192, PW = 640, PH = 330, py = (KB_CONTENT_H - PH) / 2;
    kb_panel(r, th, PX, py, PW, PH);
    font_draw(f, r, "Continue where you left off?", PX + 32, kb_ty(py + 44, 26), 26, FONT_SEMIBOLD, th->text);
    int tx = PX + 32, ty = py + 84;
    SDL_Texture *t = games_state_thumb(r, GST_AUTO, NULL, NULL);
    if (t) { SDL_Rect d = {tx, ty, GST_THUMB_W, GST_THUMB_H}; SDL_RenderCopy(r, t, NULL, &d); }
    else draw_rrect(r, tx, ty, GST_THUMB_W, GST_THUMB_H, 10, th->display_bg);
    char when[32];
    games_state_when(GST_AUTO, when, sizeof(when));
    int lx = tx + GST_THUMB_W + 24;
    font_draw(f, r, "Auto save", lx, ty + 8, 20, FONT_SEMIBOLD, th->text);
    font_draw(f, r, when, lx, ty + 40, 18, FONT_REGULAR, th->muted);
    font_draw_wrapped(f, r, games_state_busy() ? "Loading\xE2\x80\xA6" : "Saved when you last quit this game.",
                      lx, ty + 76, PX + PW - 32 - lx, 16, 24, FONT_REGULAR, th->muted);
    const char *l[2] = {"Continue", "Start fresh"};
    const kb_key_style_t s[2] = {KEY_PRI, KEY_MOD};   /* green is B (cancel), not start fresh */
    keys(r, f, th, PX + PW - 32, py + PH - 88, l, s, 2, games_state_busy() ? -1 : g_btn);
}

static void render_info(SDL_Renderer *r, font_ctx_t *f, const theme_t *th) {
    int sections = 0;
    for (int i = 0; i < g_nrows; ++i) sections += g_rows[i].section != NULL;
    const int PX = 192, PW = 640, RH = 44;
    int ph = 96 + g_nrows * RH + sections * 36 + 56 + (g_nrows ? 0 : 40);
    int py = (KB_CONTENT_H - ph) / 2, y = py + 84;
    kb_panel(r, th, PX, py, PW, ph);
    char sys[48];
    snprintf(sys, sizeof(sys), "%s", games_lib_console(g_con)->full_name);
    font_draw(f, r, "BIOS files", PX + 32, kb_ty(py + 44, 26), 26, FONT_SEMIBOLD, th->text);
    font_draw_right(f, r, sys, PX + PW - 32, kb_ty(py + 44, 18), 18, FONT_MEDIUM, th->muted);
    if (!g_nrows) { font_draw(f, r, "This system needs no BIOS files.", PX + 32, y, 20, FONT_REGULAR, th->text); y += 40; }
    for (int i = 0; i < g_nrows; ++i) {
        if (g_rows[i].section) { kb_section_label(r, f, th, PX + 32, y + 4, PW - 64, g_rows[i].section, NULL); y += 36; }
        int st = g_rows[i].st, opt = g_rows[i].need == BIOS_OPTIONAL;
        const char *s = st == BIOS_OK ? "Ok" : st == BIOS_BAD ? "Doesn't match (may not work)" : opt ? "Not added" : "Missing";
        SDL_Color c = st == BIOS_OK ? th->text : (st == BIOS_BAD || !opt) ? th->danger_ink : th->muted;
        int sw = font_measure(f, s, 16, FONT_MEDIUM);
        font_draw_ellipsis(f, r, g_rows[i].name, PX + 32, kb_ty(y + RH / 2, 18), PW - 64 - sw - 24, 18, FONT_MEDIUM, th->text);
        font_draw_right(f, r, s, PX + PW - 32, kb_ty(y + RH / 2, 16), 16, FONT_MEDIUM, c);
        y += RH;
    }
    font_draw(f, r, "Copy BIOS files to SD1/bios (exact names).", PX + 32, kb_ty(y + 30, 16), 16, FONT_REGULAR, th->muted);
}

void games_prompt_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    if (ui_console() && g_open) { games_prompt_render_big(r, f, th); return; }
    if (g_open == PROMPT_BIOS) render_bios(r, f, th);
    else if (g_open == PROMPT_RESUME) render_resume(r, f, th);
    else if (g_open == PROMPT_BIOS_INFO) render_info(r, f, th);
}

const char *games_prompt_hint(void) {
    if (ui_console() && g_open == PROMPT_BIOS && (g_hle || g_status == BIOS_BAD)) return "[A] Start Anyway  [B] Close";
    if (ui_console() && (g_open == PROMPT_BIOS || g_open == PROMPT_BIOS_INFO)) return "[B] Close";
    if (g_open == PROMPT_RESUME) return games_state_busy() ? "" : "[A] Select  [</>] Move  [B] Cancel";
    if (g_open == PROMPT_BIOS && (g_hle || g_status == BIOS_BAD)) return "[A] Select  [</>] Move  [B] Back";
    return "[A] OK  [B] Close";
}

/* ---- console ui: the same three dialogs at reading size (mock .sheet.dlg: 760 wide, 40 px title) ---- */

#define BX 132
#define BW 760
#define BP 32

static int dlg_top(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int ph, const char *title, const char *right) {
    const ui_metrics_t *m = ui_m();
    int py = (KB_CONTENT_H - ph) / 2;
    kb_panel(r, th, BX, py, BW, ph);
    int rw = right ? font_measure(f, right, m->secondary_px, FONT_MEDIUM) + 24 : 0;
    font_draw_ellipsis(f, r, title, BX + BP, py + BP, BW - 2 * BP - rw, m->title_px, FONT_SEMIBOLD, th->text);
    if (right) font_draw_right(f, r, right, BX + BW - BP, py + BP + m->title_px - m->secondary_px, m->secondary_px, FONT_MEDIUM, th->muted);
    return py;
}

static void big_resume(SDL_Renderer *r, font_ctx_t *f, const theme_t *th) {
    const ui_metrics_t *m = ui_m();
    int tw = GST_THUMB_W * 5 / 4, thh = GST_THUMB_H * 5 / 4;
    int ph = BP + m->title_px + 28 + thh + 32 + m->key_h + BP;
    int py = dlg_top(r, f, th, ph, "Continue where you left off?", NULL);
    int tx = BX + BP, ty = py + BP + m->title_px + 28;
    SDL_Texture *t = games_state_thumb(r, GST_AUTO, NULL, NULL);
    if (t) { SDL_Rect d = {tx, ty, tw, thh}; SDL_RenderCopy(r, t, NULL, &d); }
    else draw_rrect(r, tx, ty, tw, thh, 14, th->display_bg);
    char when[32];
    games_state_when(GST_AUTO, when, sizeof(when));
    int lx = tx + tw + 28, lw = BX + BW - BP - lx;
    font_draw(f, r, "Auto save", lx, ty + 4, m->primary_px, FONT_SEMIBOLD, th->text);
    font_draw_ellipsis(f, r, when, lx, ty + 4 + m->primary_px + 12, lw, m->secondary_px, FONT_MEDIUM, th->muted);
    font_draw_wrapped(f, r, games_state_busy() ? "Loading\xE2\x80\xA6" : "Saved when you last quit this game.",
                      lx, ty + 4 + m->primary_px + 12 + m->secondary_px + 18, lw, m->meta_px, m->meta_px + 8,
                      FONT_REGULAR, th->muted);
    const char *l[2] = {"Continue", "Start fresh"};
    const kb_key_style_t s[2] = {KEY_PRI, KEY_MOD};   /* green is B (cancel), not start fresh */
    keys(r, f, th, BX + BW - BP, py + ph - BP - m->key_h, l, s, 2, games_state_busy() ? -1 : g_btn);
}

static void dots_resume(const dk_t *k) {
    const theme_t *th = k->th;
    const int x = 132, y = 146, w = 760, kh = ui_px(72);
    char when[32];
    int h = 24 + 240 + 24 + kh + 20, busy = games_state_busy(), tx = x + 24 + 320 + 28, tw = x + w - 26 - tx;
    kb_veil(k->r, th, 0, 0, SCREEN_W, DK_BOT);
    draw_rrect(k->r, x, y, w, h, 26, th->surface);
    SDL_Texture *t = games_state_thumb(k->r, GST_AUTO, NULL, NULL);
    SDL_Rect q = {x + 24, y + 24, 320, 240};
    if (t) gd_fill(k, t, NULL, q, DK_PIC_R, th->surface);
    else draw_rrect(k->r, q.x, q.y, q.w, q.h, DK_PIC_R, th->surface_2);
    games_state_when(GST_AUTO, when, sizeof(when));
    int ty = y + 26 + dk_title(k, "Continue where you left off?", tx, y + 26, tw, 36, 26, 3, th->text) + 16;
    ty += dk_text(k, when, tx, ty, tw, 21, 1, FONT_SEMIBOLD, th->text) + 8;
    dk_text(k, busy ? "Loading\xE2\x80\xA6" : "Saved when you last quit", tx, ty, tw, 19, 2, FONT_MEDIUM, th->muted);
    int kw = (w - 40 - 12) / 2, ky = y + h - 20 - kh;
    gd_choice(k, (SDL_Rect){x + 20, ky, kw, kh}, "Continue", !busy && !g_btn);
    gd_choice(k, (SDL_Rect){x + 32 + kw, ky, kw, kh}, "Start fresh", !busy && g_btn);
}

static void games_prompt_render_big(SDL_Renderer *r, font_ctx_t *f, const theme_t *th) {
    if (ui_dots() && g_open == PROMPT_RESUME) { dots_resume(&(dk_t){r, f, th}); return; }
    if (g_open == PROMPT_BIOS || g_open == PROMPT_BIOS_INFO) games_bios_sheet_render(r, f, th);
    else if (g_open == PROMPT_RESUME) big_resume(r, f, th);
}
