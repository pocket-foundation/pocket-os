/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings -> system -> backup & restore (docs/system-maintenance.md §backup):
 * "back up settings and saves" runs pocket-backup create (progress + cancel);
 * the list below shows <card>/backups newest first, and A on one restores it
 * after a confirmation (default focus on cancel), then restarts. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_sys.h"
#include "domains/settings/settings_ctrl.h"
#include "core/sys_hw.h"
#include "core/ui.h"
#include "core/kb.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define MAXB 32
#define VIS (vis_rows())
#define LIST_Y (PNL_LIST_Y + (ui_console() ? PNL_PITCH + 44 : 104))

typedef struct { char name[96]; long long size; long long mtime; } bk_t;

static bk_t g_bk[MAXB];
static int  g_n, g_sel, g_top, g_confirm, g_csel;
static char g_msg[160];

static void scan(void) {
    char dir[600];
    snprintf(dir, sizeof(dir), "%.580s/backups", sys_data_root());
    g_n = 0;
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL && g_n < MAXB) {
        size_t l = strlen(e->d_name);
        if (strncmp(e->d_name, "pocketos-", 9) != 0 || l < 8 || strcmp(e->d_name + l - 7, ".tar.gz") != 0 || l >= 96) continue;
        char p[720];
        struct stat st;
        snprintf(p, sizeof(p), "%s/%s", dir, e->d_name);
        if (stat(p, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        snprintf(g_bk[g_n].name, sizeof(g_bk[0].name), "%s", e->d_name);
        g_bk[g_n].size = (long long)st.st_size;
        g_bk[g_n].mtime = (long long)st.st_mtime;
        ++g_n;
    }
    closedir(d);
    for (int i = 1; i < g_n; ++i)   /* newest first: the name's stamp, then mtime */
        for (int k = i; k > 0; --k) {
            const char *a = strrchr(g_bk[k - 1].name, '-'), *b = strrchr(g_bk[k].name, '-');
            int c = strcmp(a ? a - 8 : "", b ? b - 8 : "");
            if (c > 0 || (c == 0 && g_bk[k - 1].mtime >= g_bk[k].mtime)) break;
            bk_t t = g_bk[k]; g_bk[k] = g_bk[k - 1]; g_bk[k - 1] = t;
        }
}

/* "pocketos-backup-20261206-140233.tar.gz" -> "6 dec 2026 · 14:02". */
static void label(const char *name, char *out, size_t cap) {
    static const char *const mon[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    const char *dash = strrchr(name, '-');
    int y, m, d, hh, mm;
    int before = strstr(name, "before-reset") != NULL;
    if (dash && dash - name >= 8 && sscanf(dash - 8, "%4d%2d%2d-%2d%2d", &y, &m, &d, &hh, &mm) == 5 && m >= 1 && m <= 12)
        snprintf(out, cap, "%s%d %s %d \xC2\xB7 %02d:%02d", before ? "Before reset \xC2\xB7 " : "", d, mon[m - 1], y, hh, mm);
    else snprintf(out, cap, "%s", name);
}

void bak_open(void) {
    scan();
    g_sel = 0;
    g_top = 0;
    g_confirm = 0;
    g_msg[0] = '\0';
}

const char *bak_summary(void) {
    static char buf[40];
    job_state_t j;
    job_get(&j);
    if (j.running && j.kind == JOB_BACKUP) {
        snprintf(buf, sizeof(buf), "Backing up %d %%", j.total > 0 ? (int)(j.done * 100 / j.total) : 0);
        return buf;
    }
    scan();
    if (g_n == 0) return "No backups yet";
    snprintf(buf, sizeof(buf), g_n == 1 ? "1 backup" : "%d backups", g_n);
    return buf;
}

static void start(int kind, const char *file) {
    const char *b = sys_helper("pocket-backup");
    char path[720];
    snprintf(path, sizeof(path), "%.580s/backups/%s", sys_data_root(), file ? file : "");
    const char *argv[] = {b, kind == JOB_BACKUP ? "create" : "restore", file ? path : NULL, NULL};
    const char *why = sys_guard(kind == JOB_BACKUP ? 64LL * 1024 * 1024 : 0, 0);
    g_msg[0] = '\0';
    if (!b) snprintf(g_msg, sizeof(g_msg), "The backup tool is not installed");
    else if (why) snprintf(g_msg, sizeof(g_msg), "%s", why);
    else if (job_start(kind, argv) != 0)
        snprintf(g_msg, sizeof(g_msg), job_busy() ? "Another task is still running" : "Not available here");
}

/* Backups shown at once: 5 in modern; console fits what is left above a two-line footer. */
static int vis_rows(void) {
    if (!ui_console()) return 5;
    return ui_rows_fit(PNL_Y + PNL_H - 2 * pn_line(pn_body_px()) - 16 - LIST_Y, PNL_ROW_H, PNL_PITCH - PNL_ROW_H);
}

void bak_tick(app_ctx_t *ctx) {
    job_state_t j;
    job_get(&j);
    if (!j.finished || (j.kind != JOB_BACKUP && j.kind != JOB_RESTORE)) return;
    job_clear();
    if (j.kind == JOB_RESTORE && j.exit_code == 0) { prefs_let_go(0); shell_restart(ctx); return; }
    if (j.kind == JOB_BACKUP && j.exit_code == 0) {
        shell_toast(ctx, "Backup saved", 0);
        sys_low_space_check(ctx);
        scan();
        g_sel = 1;
        g_top = 0;
        return;
    }
    if (j.cancelled) { snprintf(g_msg, sizeof(g_msg), "Backup cancelled: nothing was saved"); return; }
    snprintf(g_msg, sizeof(g_msg), "%s", j.error[0] ? j.error : (j.kind == JOB_BACKUP ? "The backup failed" : "Restoring failed"));
    shell_toast(ctx, j.kind == JOB_BACKUP ? "Backup failed" : "Restore failed", 1);
}

static int running(job_state_t *j) {
    job_get(j);
    return j->running && (j->kind == JOB_BACKUP || j->kind == JOB_RESTORE);
}

int bak_on_action(app_ctx_t *ctx, input_action_t act) {
    (void)ctx;
    job_state_t j;
    if (running(&j)) {
        if (act == ACT_CONFIRM && j.kind == JOB_BACKUP) job_cancel();
        return act != ACT_BACK || j.kind == JOB_RESTORE;   /* a backup goes on behind the settings screen */
    }
    if (g_confirm) {
        if (act == ACT_BACK) g_confirm = 0;
        else if (act == ACT_LEFT) g_csel = 0;
        else if (act == ACT_RIGHT) g_csel = 1;
        else if (act == ACT_CONFIRM) {
            g_confirm = 0;
            if (g_csel == 1 && g_sel >= 1 && g_sel <= g_n) start(JOB_RESTORE, g_bk[g_sel - 1].name);
        }
        return 1;
    }
    if (act == ACT_BACK) return 0;
    if (!ui_list_nav(act, &g_sel, g_n + 1, VIS) && act == ACT_CONFIRM) {
        if (g_sel == 0) start(JOB_BACKUP, NULL);
        else { g_confirm = 1; g_csel = 0; }
    }
    if (g_sel >= 1) {
        if (g_sel - 1 < g_top) g_top = g_sel - 1;
        if (g_sel - 1 >= g_top + VIS) g_top = g_sel - VIS;
    }
    return 1;
}

static void confirm_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = ui_console(), tp = pn_big_px(), vp = pn_value_px(), bp = pn_body_px();
    int w = con ? 840 : 720, h = con ? 440 : 380, x = (SCREEN_W - w) / 2, y = con ? 150 : 176;
    kb_panel(r, th, x, y, w, h);
    char when[80];
    label(g_bk[g_sel - 1].name, when, sizeof(when));
    font_draw(f, r, "Restore this backup?", x + 32, kb_ty(y + (con ? 54 : 50), tp), tp, FONT_SEMIBOLD, th->text);
    font_draw_ellipsis(f, r, when, x + 32, kb_ty(y + (con ? 102 : 92), vp), w - 64, vp, FONT_MEDIUM, th->text);
    font_draw_wrapped(f, r, "Your settings, controls and saves are replaced by the ones in the backup. "
                      "Saves made since then with the same name are overwritten. The handheld will restart automatically when it's done.", x + 32, y + (con ? 134 : 124), w - 64, bp,
                      con ? pn_line(bp) : 26, FONT_MEDIUM, th->muted);
    static const char *const lbl[2] = {"Cancel", "Restore and restart"};
    static const int st[2] = {KEY_ESC, KEY_DNG};
    sys_keys(ctx, r, x + 32, y + h - 32 - pn_key_h(), lbl, st, 2, g_csel);
}

void bak_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    ctrl_panel(ctx, r, "Backup and restore", "In backups on the card");
    job_state_t j;
    int con = ui_console(), x = PNL_X + 32, w = PNL_W - 64, bp = pn_body_px();
    if (running(&j)) {
        int back = j.kind == JOB_BACKUP, tp = pn_big_px();
        font_draw(f, r, back ? "Backing up settings and saves\xE2\x80\xA6" : "Restoring\xE2\x80\xA6", x, kb_ty(PNL_Y + (con ? 140 : 120), tp), tp,
                  FONT_SEMIBOLD, th->text);
        font_draw_wrapped(f, r, back ? "You can leave this screen: the backup keeps going." :
                          "Don't turn the handheld off. It will restart automatically when it's done.",
                          x, PNL_Y + (con ? 172 : 148), w, bp, con ? pn_line(bp) : 26, FONT_MEDIUM, back ? th->muted : th->danger_ink);
        sys_progress(ctx, r, x, PNL_Y + (con ? 260 : 220), w, j.done, j.total, 0);
        if (back) {
            static const char *const lbl[1] = {"Cancel backup"};
            static const int st[1] = {KEY_MOD};
            sys_keys(ctx, r, x, PNL_Y + PNL_H - 32 - pn_key_h(), lbl, st, 1, 0);
        }
        return;
    }
    if (g_sel >= 1 && g_sel - 1 >= g_top + VIS) g_top = g_sel - VIS;   /* text size / interface changed */
    if (g_confirm) kb_focus_suppress(1);
    ctrl_row_t row0 = {"Back up settings and saves", "Settings, controls, playlists, saves and save states", NULL, 2, 0, 0};
    ctrl_row_at(ctx, r, PNL_LIST_Y, &row0, g_sel == 0);
    kb_section_label(r, f, th, x, LIST_Y - (con ? 34 : 24), w, "Restore from a backup", NULL);
    if (g_n == 0)
        font_draw(f, r, "No backups yet", x, kb_ty(LIST_Y + 32, pn_value_px()), pn_value_px(), FONT_MEDIUM, th->muted);
    for (int i = 0; i < VIS && g_top + i < g_n; ++i) {
        const bk_t *b = &g_bk[g_top + i];
        char lab[80], sz[24];
        label(b->name, lab, sizeof(lab));
        sys_fmt_bytes(b->size, sz, sizeof(sz));
        ctrl_row_t row = {lab, NULL, sz, 2, 0, 0};
        ctrl_row_at(ctx, r, LIST_Y + i * PNL_PITCH, &row, g_sel == g_top + i + 1);
    }
    const char *foot = g_msg[0] ? g_msg : "Games, music, videos, books and photos are not in a backup. Wi-Fi passwords are not saved either.";
    font_draw_wrapped(f, r, foot, x, LIST_Y + VIS * PNL_PITCH + 4, w, bp, con ? pn_line(bp) : 24, FONT_MEDIUM, g_msg[0] ? th->danger_ink : th->muted);
    if (g_confirm) { kb_focus_suppress(0); confirm_render(ctx, r); }
}

const char *bak_hint(void) {
    job_state_t j;
    if (running(&j)) return j.kind == JOB_BACKUP ? "[A] Cancel backup  [B] Back" : "Restoring \xC2\xB7 please wait";
    if (g_confirm) return "[Left/Right] Choose  [A] OK  [B] Cancel";
    return g_sel == 0 ? "[Up/Down] Choose  [A] Back up  [B] Back" : "[Up/Down] Choose  [A] Restore  [B] Back";
}
