/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Files transfer UI: progress panel (hide it and keep browsing; the hint bar
 * shows "copying 42%"), the name-conflict dialog (skip is the safe default
 * focus, replace is red and says it overwrites, "apply to all"), and the
 * results sheet listing what failed. Polls xf_get() per frame only. */
#include "domains/files/files_dots.h"

#include <stdio.h>
#include <string.h>
#include "core/kb.h"
#include "core/ui.h"
#include "core/kb_form.h"

static int g_foc;            /* progress panel: 0 keep browsing, 1 cancel */
static int g_cf_sel, g_cf_all; /* conflict: 0 skip, 1 keep both, 2 replace, 3 apply-to-all row */
static int g_done_seen, g_ask_told, g_result_pending;

const char *fs_xfer_verb(xf_op_t op, int past) {
    if (op == XF_GET) return past ? "Downloaded" : "Downloading";
    if (op == XF_PUT) return past ? "Uploaded" : "Uploading";
    if (op == XF_MOVE) return past ? "Moved" : "Moving";
    if (op == XF_DELETE) return past ? "Deleted" : "Deleting";
    return past ? "Copied" : "Copying";
}

int fs_xfer_pct(void) {
    xf_status_t s; xf_get(&s);
    if (s.state == XS_IDLE) return -1;
    if (s.state == XS_DONE) return 100;
    if (s.bytes_total > 0) return (int)(s.bytes_done * 100 / s.bytes_total);
    return s.files_total > 0 ? s.files_done * 100 / s.files_total : 0;
}

int fs_xfer_begin(app_ctx_t *ctx, int op, const char *src_dir, const char (*names)[FS_NAME], int n, const char *dst) {
    int rc = xf_start((xf_op_t)op, src_dir, names, n, dst);
    if (rc == -1) { shell_toast(ctx, "A transfer is already running", 1); return -1; }
    if (rc != 0) { shell_toast(ctx, "Couldn't start the transfer", 1); return -1; }
    g_foc = 0; g_cf_sel = 0; g_cf_all = 0; g_done_seen = 0; g_ask_told = 0; g_result_pending = 0;
    fs_sheet = SHEET_XFER;
    return 0;
}

int fs_xfer_begin_net(app_ctx_t *ctx, int op, const char *srv, const char *src_dir, const char (*names)[FS_NAME], int n,
                      const char *dst, int policy) {
    int rc = xf_start_net((xf_op_t)op, srv, src_dir, names, n, dst, policy);
    if (rc == -1) { shell_toast(ctx, "A transfer is already running", 1); return -1; }
    if (rc != 0) { shell_toast(ctx, "Couldn't start the transfer", 1); return -1; }
    g_foc = 0; g_cf_sel = 0; g_cf_all = 0; g_done_seen = 0; g_ask_told = 0; g_result_pending = 0;
    fs_sheet = SHEET_XFER;
    return 0;
}

int fs_xfer_foc(int *apply_all) { *apply_all = g_cf_all; return g_cf_sel; }

int fs_xfer_modal(void) { xf_status_t s; xf_get(&s); return s.state == XS_ASK; }

static void close_result(void) {
    xf_finish();
    g_result_pending = 0;
    fs_sheet = SHEET_NONE;
    if (fs_lvl == LVL_BROWSE) fs_reload_select(fs_count > 0 ? fs_entries[fs_sel].name : NULL);
}

void fs_xfer_action(app_ctx_t *ctx, input_action_t act) {
    (void)ctx;
    xf_status_t s; xf_get(&s);
    if (s.state == XS_ASK) {
        if (act == ACT_BACK) { xf_answer(XC_SKIP, g_cf_all); g_cf_sel = 0; return; }
        if (act == ACT_UP || act == ACT_DOWN) { g_cf_sel = (g_cf_sel == 3) ? 0 : 3; return; }
        if (act == ACT_LEFT && g_cf_sel < 3)  { g_cf_sel = (g_cf_sel + 2) % 3; return; }
        if (act == ACT_RIGHT && g_cf_sel < 3) { g_cf_sel = (g_cf_sel + 1) % 3; return; }
        if (act != ACT_CONFIRM) return;
        if (g_cf_sel == 3) { g_cf_all = !g_cf_all; return; }
        xf_answer(g_cf_sel == 2 ? XC_REPLACE : g_cf_sel == 1 ? XC_KEEP : XC_SKIP, g_cf_all);
        g_cf_sel = 0;
        return;
    }
    if (fs_sheet == SHEET_RESULT) { if (act == ACT_BACK || act == ACT_CONFIRM) close_result(); return; }
    if (act == ACT_BACK) { fs_sheet = SHEET_NONE; return; }   /* hide: keeps running */
    if (ui_dots()) {   /* the two keys carry their buttons: A leaves it running, X stops it */
        if (act == ACT_CTX && s.state != XS_DONE) xf_cancel();
        else if (act == ACT_CONFIRM) fs_sheet = SHEET_NONE;
        return;
    }
    if (act == ACT_LEFT || act == ACT_RIGHT) { g_foc = !g_foc; return; }
    if (act != ACT_CONFIRM) return;
    if (s.state == XS_DONE || g_foc == 0) { fs_sheet = SHEET_NONE; return; }
    xf_cancel();
}

void fs_xfer_tick(app_ctx_t *ctx, int files_on_top) {
    xf_status_t s; xf_get(&s);
    if (s.state == XS_ASK && !files_on_top && !g_ask_told) {
        g_ask_told = 1;
        shell_toast(ctx, "A name is already taken: open files to choose", 1);
    }
    if (s.state != XS_ASK) g_ask_told = 0;
    if (g_result_pending && files_on_top && (fs_sheet == SHEET_NONE || fs_sheet == SHEET_XFER)) fs_sheet = SHEET_RESULT;
    if (s.state != XS_DONE || g_done_seen) return;
    g_done_seen = 1;
    char m[96], a[24], b[24];
    int bad = s.nerr > 0;
    if (s.fatal == XE_NOSPACE) {
        fs_fsize(a, sizeof(a), (off_t)s.need, 0); fs_fsize(b, sizeof(b), (off_t)s.avail, 0);
        snprintf(m, sizeof(m), "Not enough space: needs %s, %s free", a, b);
        for (char *p = m; *p; ++p) if (*p >= 'A' && *p <= 'Z') *p = (char)(*p - 'A' + 'a');
    } else if (s.fatal == XE_NET) snprintf(m, sizeof(m), "%s", s.why);
    else if (s.fatal == XE_INTO_SELF) snprintf(m, sizeof(m), "Can't put a folder inside itself");
    else if (s.fatal) snprintf(m, sizeof(m), "Couldn't start the transfer");
    else if (s.cancelled) snprintf(m, sizeof(m), "Stopped \xC2\xB7 %d of %d %s", s.ok, s.items, fs_xfer_verb(s.op, 1));
    else if (bad) snprintf(m, sizeof(m), "%d file%s couldn't be %s", s.nerr, s.nerr == 1 ? "" : "s", fs_xfer_verb(s.op, 1));
    else if (s.dry) snprintf(m, sizeof(m), "Snapshot mode: files untouched");
    else snprintf(m, sizeof(m), "%s %d item%s", fs_xfer_verb(s.op, 1), s.ok, s.ok == 1 ? "" : "s");
    shell_toast(ctx, m, bad || s.fatal);
    if (bad) {
        g_result_pending = 1;
        if (files_on_top && (fs_sheet == SHEET_NONE || fs_sheet == SHEET_XFER)) fs_sheet = SHEET_RESULT;
        return;
    }
    xf_finish();
    if (fs_sheet == SHEET_XFER) fs_sheet = SHEET_NONE;
    if (files_on_top && fs_lvl == LVL_BROWSE && fs_sheet == SHEET_NONE) fs_reload_select(fs_count > 0 ? fs_entries[fs_sel].name : NULL);
}

const char *fs_xfer_hint(void) {
    xf_status_t s; xf_get(&s);
    if (s.state == XS_ASK) return "[Arrows] Move   [A] Choose   [B] Skip";
    if (fs_sheet == SHEET_RESULT) return "[A / B] Done";
    if (fs_sheet == SHEET_XFER) return s.state == XS_DONE ? "[A / B] Close" : "[Left/Right] Move   [A] Choose   [B] Hide";
    return NULL;
}

const char *fs_xfer_meta(void) {
    static char m[40];
    xf_status_t s; xf_get(&s);
    if (s.state == XS_PLAN) snprintf(m, sizeof(m), "Preparing\xE2\x80\xA6");
    else if (s.state == XS_RUN) snprintf(m, sizeof(m), "%s %d%%", fs_xfer_verb(s.op, 0), fs_xfer_pct());
    else if (s.state == XS_ASK) snprintf(m, sizeof(m), "Waiting for you");
    else return NULL;
    return m;
}

static void eta_text(char *o, size_t c, const xf_status_t *s) {
    char sp[24];
    if (s->bps <= 0 || s->bytes_total <= 0) { snprintf(o, c, "%s", s->state == XS_DONE ? "Finished" : ""); return; }
    fs_fsize(sp, sizeof(sp), (off_t)s->bps, 0);
   
    if (s->eta_s < 0) snprintf(o, c, "%s/s", sp);
    else if (s->eta_s < 60) snprintf(o, c, "%s/s \xC2\xB7 about %d s left", sp, s->eta_s < 1 ? 1 : s->eta_s);
    else if (s->eta_s < 3600) snprintf(o, c, "%s/s \xC2\xB7 about %d min left", sp, (s->eta_s + 30) / 60);
    else snprintf(o, c, "%s/s \xC2\xB7 about %d h %d min left", sp, s->eta_s / 3600, (s->eta_s % 3600) / 60);
}

static void render_progress(app_ctx_t *ctx, SDL_Renderer *r, const xf_status_t *s) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    pm_t P = fs_pm();
    int pw = P.pw, px = (SCREEN_W - pw) / 2, kh = P.c ? P.kh : 56;
    int ph = P.c ? 270 + kh + P.pad : 360, py = P.c ? TOPBAR_H + (KB_CONTENT_H - TOPBAR_H - ph) / 2 : 170;
    int x = px + P.pad, iw = pw - 2 * P.pad;
    kb_panel(r, th, px, py, pw, ph);
    char t[96], pc[16], l1[96], l2[96], a[24], b[24];
    snprintf(t, sizeof(t), "%s %d item%s", fs_xfer_verb(s->op, 0), s->items, s->items == 1 ? "" : "s");
    int hy = P.c ? py + 48 : py + 40;
    font_draw(f, r, t, x, kb_ty(hy, P.t), P.t, FONT_SEMIBOLD, th->text);
    int p = fs_xfer_pct();
    snprintf(pc, sizeof(pc), "%d%%", p < 0 ? 0 : p);
    font_draw_tnum_right(f, r, pc, px + pw - P.pad, kb_ty(hy, P.t), P.t, FONT_SEMIBOLD, th->text);
    const char *cur = s->state == XS_PLAN ? "Preparing\xE2\x80\xA6" : s->cur[0] ? s->cur : " ";
    font_draw_ellipsis(f, r, cur, x, kb_ty(P.c ? py + 104 : py + 92, P.p), iw, P.p, FONT_SEMIBOLD, s->state == XS_PLAN ? th->muted : th->text);
    int bar_y = P.c ? py + 136 : py + 122;
    if (P.c) {   /* Roomy bar: 14 px */
        double fr = p < 0 ? 0.0 : p / 100.0;
        draw_rrect(r, x, bar_y, iw, 14, 7, th->track);
        if (fr > 0) draw_rrect(r, x, bar_y, (int)(iw * fr) < 14 ? 14 : (int)(iw * fr), 14, 7, th->text);
    } else kb_progress(r, th, x, bar_y, iw, p < 0 ? 0.0 : p / 100.0);
    if (s->state == XS_PLAN) snprintf(l1, sizeof(l1), "%d file%s found", s->files_total, s->files_total == 1 ? "" : "s");
    else if (s->bytes_total > 0) {
        fs_fsize(a, sizeof(a), (off_t)s->bytes_done, 0); fs_fsize(b, sizeof(b), (off_t)s->bytes_total, 0);
       
        snprintf(l1, sizeof(l1), "%s of %s \xC2\xB7 %d of %d file%s", a, b, s->files_done, s->files_total, s->files_total == 1 ? "" : "s");
    } else snprintf(l1, sizeof(l1), "%d of %d", s->files_done, s->files_total);
    font_draw_tnum(f, r, l1, x, kb_ty(P.c ? py + 190 : py + 166, P.s), P.s, FONT_MEDIUM, th->muted);
    eta_text(l2, sizeof(l2), s);
    if (s->nerr > 0) { size_t L = strlen(l2); snprintf(l2 + L, sizeof(l2) - L, "%s%d problem%s", L ? " \xC2\xB7 " : "", s->nerr, s->nerr == 1 ? "" : "s"); }
    font_draw_tnum(f, r, l2, x, kb_ty(P.c ? py + 228 : py + 198, P.s), P.s, FONT_MEDIUM, s->nerr ? th->danger_ink : th->muted);
    int ky = P.c ? py + ph - P.pad - kh : py + ph - 92, kw = P.c ? 300 : 250, cw = P.c ? 240 : 200;
    int done = s->state == XS_DONE;
    SDL_Color lg = kb_key(r, th, x, ky, kw, kh, KEY_PRI, done || g_foc == 0);
    font_draw_center(f, r, done ? "Close" : "Keep browsing", x + kw / 2, kb_ty(ky + kh / 2, P.p), P.p, FONT_SEMIBOLD, lg);
    if (!done) {
        lg = kb_key(r, th, x + kw + 20, ky, cw, kh, KEY_ALPHA, g_foc == 1);
        font_draw_center(f, r, s->cancelled ? "Stopping\xE2\x80\xA6" : "Cancel", x + kw + 20 + cw / 2, kb_ty(ky + kh / 2, P.p), P.p, FONT_SEMIBOLD, lg);
    }
    if (s->dry) font_draw_right(f, r, P.c ? "Snapshot: no writes" : "Snapshot: nothing is written", px + pw - P.pad, kb_ty(ky + kh / 2, P.mt), P.mt, FONT_MEDIUM, th->muted);
}

static void render_conflict(app_ctx_t *ctx, SDL_Renderer *r, const xf_status_t *s) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    pm_t P = fs_pm();
    int pw = P.c ? 820 : 640, px = (SCREEN_W - pw) / 2, kh = P.c ? P.kh : 56, rh = P.c ? ui_m()->row_h_sm : 64;
    int ph = P.c ? 196 + kh + 20 + rh + P.pad - 8 : 344, py = P.c ? TOPBAR_H + (KB_CONTENT_H - TOPBAR_H - ph) / 2 : 180;
    int x = px + P.pad, iw = pw - 2 * P.pad;
    kb_panel(r, th, px, py, pw, ph);
    font_draw_ellipsis(f, r, s->ask_dir ? "A folder with this name is here" : "A file with this name is here", x, kb_ty(P.c ? py + 48 : py + 40, P.t), iw, P.t, FONT_SEMIBOLD, th->text);
    font_draw_ellipsis(f, r, s->ask_name, x, kb_ty(P.c ? py + 102 : py + 90, P.p), iw, P.p, FONT_SEMIBOLD, th->text);
    font_draw_ellipsis(f, r, s->ask_dir ? "Replace merges them: files with the same name are overwritten."
                                        : "Replace overwrites the file that's already here.",
                       x, kb_ty(P.c ? py + 146 : py + 132, P.s), iw, P.s, FONT_MEDIUM, th->muted);
    static const kb_btn_t k[3] = {{"Skip", KEY_ALPHA, 0}, {"Keep both", KEY_ALPHA, 0}, {"Replace", KEY_DNG, 0}};
    int ky = P.c ? py + 188 : py + 170;
    kb_buttons_fill(r, f, th, x, ky, iw, kh, P.p, k, 3, g_cf_sel);
    int ry = P.c ? ky + kh + 20 : py + 256, rx = px + 20, rw = pw - 40, foc = (g_cf_sel == 3);
    kb_list_row(r, th, rx, ry, rw, rh, foc);
    int tg = kb_toggle_w(), cy = ry + rh / 2;
    font_draw(f, r, "Apply to all", px + 40, kb_ty(P.c ? cy - rh * 15 / 100 : ry + 24, P.p), P.p, FONT_SEMIBOLD, kb_row_fg(th, foc));
    font_draw_ellipsis(f, r, "Same choice for the rest of this transfer", px + 40, kb_ty(P.c ? cy + rh * 17 / 100 : ry + 48, P.mt),
                       rw - 40 - tg - 20, P.mt, FONT_REGULAR, kb_row_muted(th, foc));
    kb_toggle(r, th, px + pw - 40 - tg, cy - kb_toggle_h() / 2, g_cf_all);
}

static void render_result(app_ctx_t *ctx, SDL_Renderer *r, const xf_status_t *s) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    pm_t P = fs_pm();
    int pw = P.pw, px = (SCREEN_W - pw) / 2, py = P.c ? TOPBAR_H + 12 : 100, ph = P.c ? KB_CONTENT_H - 12 - py : 500;
    int x = px + P.pad, iw = pw - 2 * P.pad, kh = P.c ? P.kh : 56, lp = P.c ? P.p + P.mt + 24 : 52;
    kb_panel(r, th, px, py, pw, ph);
    char t[80];
    snprintf(t, sizeof(t), "%d file%s couldn't be %s", s->nerr, s->nerr == 1 ? "" : "s", fs_xfer_verb(s->op, 1));
    font_draw(f, r, t, x, kb_ty(P.c ? py + 48 : py + 40, P.t), P.t, FONT_SEMIBOLD, th->text);
    snprintf(t, sizeof(t), "%d of %d item%s %s", s->ok, s->items, s->items == 1 ? "" : "s", fs_xfer_verb(s->op, 1));
    font_draw(f, r, t, x, kb_ty(P.c ? py + 90 : py + 74, P.s), P.s, FONT_MEDIUM, th->muted);
    int top = P.c ? py + 122 : py + 104, max = P.c ? (py + ph - P.pad - kh - 40 - top) / lp : 6, shown = 0;
    for (int i = 0; i < s->nerr && shown < max; ++i, ++shown) {
        char nm[XF_NAME]; const char *why = "";
        if (!xf_error(i, nm, sizeof(nm), &why)) break;
        int ry = top + shown * lp;
        font_draw_ellipsis(f, r, nm, x, kb_ty(ry + (P.c ? P.p / 2 + 4 : 16), P.c ? P.p : 18), iw, P.c ? P.p : 18, FONT_SEMIBOLD, th->text);
        font_draw_ellipsis(f, r, why, x, kb_ty(ry + (P.c ? P.p + 12 + P.mt / 2 : 38), P.mt), iw, P.mt, FONT_REGULAR, th->danger_ink);
    }
    if (s->nerr > shown) {
        snprintf(t, sizeof(t), "And %d more", s->nerr - shown);
        font_draw(f, r, t, x, kb_ty(top + shown * lp + (P.c ? P.mt / 2 + 4 : 16), P.mt), P.mt, FONT_MEDIUM, th->muted);
    }
    int kw = P.c ? 200 : 160, ky = P.c ? py + ph - P.pad - kh : py + ph - 84;
    SDL_Color lg = kb_key(r, th, px + pw - P.pad - kw, ky, kw, kh, KEY_PRI, 1);
    font_draw_center(f, r, "Ok", px + pw - P.pad - kw / 2, kb_ty(ky + kh / 2, P.p), P.p, FONT_SEMIBOLD, lg);
}

void fs_xfer_render(app_ctx_t *ctx, SDL_Renderer *r) {
    xf_status_t s; xf_get(&s);
    if (s.state == XS_ASK) render_conflict(ctx, r, &s);
    else if (fs_sheet == SHEET_RESULT && s.state == XS_DONE) render_result(ctx, r, &s);
    else if (fs_sheet == SHEET_XFER && s.state != XS_IDLE) render_progress(ctx, r, &s);
}
