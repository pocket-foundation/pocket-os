/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings -> system panels: routing, row summaries, guard rails and the
 * drawing shared by the updates / storage / backup / reset panels and the
 * setup wizard (settings_sys.h). */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_sys.h"
#include "domains/settings/settings_screen.h"
#include "core/kb.h"
#include "core/sys_hw.h"
#include "core/kb_form.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>

#define LOW_SPACE (500LL * 1024 * 1024)

static int g_open;

void settings_sys_open(app_ctx_t *ctx, int which) {
    (void)ctx;
    g_open = which;
    switch (which) {
    case SYS_UPDATES:  upd_open(); break;
    case SYS_STORAGE:  stor_open(); break;
    case SYS_BACKUP:   bak_open(); break;
    case SYS_RESET:    rst_open(0); break;
    case SYS_PREVIOUS: rst_open(1); break;
    case SYS_SETUP:    setup_open(); break;
    case SYS_HISTORY:  hist_open(); break;
    case SYS_ABOUT:    about_open(); break;
    case SYS_ACHV:     acc_open(); break;
    default:           g_open = SYS_NONE; break;
    }
}

int settings_sys_is_open(void) { return g_open != SYS_NONE; }
int settings_sys_which(void)   { return g_open; }

void settings_sys_on_action(app_ctx_t *ctx, input_action_t act) {
    int still = 0;
    switch (g_open) {
    case SYS_UPDATES:  still = upd_on_action(ctx, act); break;
    case SYS_STORAGE:  still = stor_on_action(ctx, act); break;
    case SYS_BACKUP:   still = bak_on_action(ctx, act); break;
    case SYS_RESET: case SYS_PREVIOUS: still = rst_on_action(ctx, act); break;
    case SYS_SETUP:    still = setup_on_action(ctx, act); break;
    case SYS_HISTORY:  still = hist_on_action(ctx, act); break;
    case SYS_ABOUT:    still = about_on_action(ctx, act); break;
    case SYS_ACHV:     still = acc_on_action(ctx, act); break;
    default: break;
    }
    if (!still) g_open = SYS_NONE;
}

void settings_sys_render(app_ctx_t *ctx, SDL_Renderer *r) {
    switch (g_open) {
    case SYS_UPDATES:  upd_render(ctx, r); break;
    case SYS_STORAGE:  stor_render(ctx, r); break;
    case SYS_BACKUP:   bak_render(ctx, r); break;
    case SYS_RESET: case SYS_PREVIOUS: rst_render(ctx, r); break;
    case SYS_SETUP:    setup_render(ctx, r); break;
    case SYS_HISTORY:  hist_render(ctx, r); break;
    case SYS_ABOUT:    about_render(ctx, r); break;
    case SYS_ACHV:     acc_render(ctx, r); break;
    default: break;
    }
}

const char *settings_sys_hint(void) {
    switch (g_open) {
    case SYS_UPDATES:  return upd_hint();
    case SYS_STORAGE:  return stor_hint();
    case SYS_BACKUP:   return bak_hint();
    case SYS_RESET: case SYS_PREVIOUS: return rst_hint();
    case SYS_SETUP:    return setup_hint();
    case SYS_HISTORY:  return hist_hint();
    case SYS_ABOUT:    return about_hint();
    case SYS_ACHV:     return acc_hint();
    default:           return NULL;
    }
}

const char *settings_sys_summary(int which) {
    switch (which) {
    case SYS_UPDATES:  return upd_summary();
    case SYS_STORAGE:  return stor_summary();
    case SYS_BACKUP:   return bak_summary();
    case SYS_PREVIOUS: return rst_prev_summary();
    case SYS_HISTORY:  return hist_summary();
    case SYS_ACHV:     return acc_summary();
    default:           return "";
    }
}

void settings_sys_sync(void) {
    stor_summary();   /* statvfs once per screen entry, not per frame */
}

/* Shell, every frame on any screen (settings_screen.h): finished jobs report
 * even when the user has left settings. */
void settings_sys_tick(app_ctx_t *ctx) {
    upd_tick(ctx);
    bak_tick(ctx);
    rst_tick(ctx);
    acc_tick(ctx, g_open == SYS_ACHV);
}
void settings_sys_frame(app_ctx_t *ctx) { settings_sys_tick(ctx); }
void settings_sys_low_space(app_ctx_t *ctx) { sys_low_space_check(ctx); }

int settings_sys_animating(void) { return rst_animating(); }

/* Download / install / backup / restore running: keep the screen on (main_idle.c). */
int settings_sys_busy(void) {
    if (!job_busy()) return 0;
    job_state_t j;
    job_get(&j);
    if (j.kind == JOB_DOWNLOAD && settings_update_background()) return 0;   /* the policy's download: the screen may go dark */
    return j.kind == JOB_DOWNLOAD || j.kind == JOB_APPLY || j.kind == JOB_BACKUP ||
           j.kind == JOB_RESTORE || j.kind == JOB_RESET;
}

int settings_backup_running(void) {
    job_state_t j;
    job_get(&j);
    return j.running && j.kind == JOB_BACKUP;
}
void settings_backup_stop(void) { if (settings_backup_running()) job_cancel(); }

/* ---------------- shared helpers ---------------- */

const char *sys_version(void) {
    static char ver[32];
    if (ver[0]) return ver;
    const char *e = getenv("POCKET_VERSION");
    if (e && e[0]) snprintf(ver, sizeof(ver), "%.30s", e);
    FILE *fp = ver[0] ? NULL : fopen("/etc/pocketos/version", "r");
    if (fp) { if (fgets(ver, sizeof(ver), fp)) ver[strcspn(ver, "\r\n")] = '\0'; fclose(fp); }
    if (!ver[0]) snprintf(ver, sizeof(ver), "0.1.0");
    return ver;
}

void sys_fmt_bytes(long long b, char *out, size_t cap) {
    double v = (double)(b < 0 ? 0 : b);
    if (v >= 1e9)      snprintf(out, cap, "%.1f GB", v / 1e9);
    else if (v >= 1e7) snprintf(out, cap, "%.0f MB", v / 1e6);
    else if (v >= 1e6) snprintf(out, cap, "%.1f MB", v / 1e6);
    else               snprintf(out, cap, "%.0f KB", v / 1e3 + (b > 0 && v < 1e3 ? 1 : 0));
}

int sys_free_bytes(const char *path, long long *free_b, long long *total_b) {
    struct statvfs vs;
    if (statvfs(path, &vs) != 0 || vs.f_blocks == 0) return -1;
    if (free_b)  *free_b  = (long long)vs.f_bavail * (long long)vs.f_frsize;
    if (total_b) *total_b = (long long)vs.f_blocks * (long long)vs.f_frsize;
    return 0;
}

const char *sys_guard(long long need_free, int wifi) {
    static char msg[96];
    int pct = -1, chg = 0;
    sys_hw_get_battery(&pct, &chg);
    if (pct >= 0 && pct < 30 && !sys_hw_charger_present()) return "Charge to 30 % or plug in the charger first";
    if (wifi) {
        const char *fake = getenv("POCKET_NET_FAKE");   /* desktop / snapshot */
        int up = sys_hw_is_handheld() ? sys_hw_wifi_state() == 1 : (!fake || !fake[0] || !strcmp(fake, "connected"));
        if (!up) return "Connect to Wi-Fi first";
    }
    long long fr = 0;
    if (need_free > 0 && sys_free_bytes(sys_data_root(), &fr, NULL) == 0 && fr < need_free) {
        char need[24], have[24];
        sys_fmt_bytes(need_free, need, sizeof(need));
        sys_fmt_bytes(fr, have, sizeof(have));
        snprintf(msg, sizeof(msg), "Not enough space: needs %s free, %s left", need, have);
        return msg;
    }
    return NULL;
}

void sys_low_space_check(app_ctx_t *ctx) {
    static int warned;
    long long fr = 0, tot = 0;
    if (warned || sys_free_bytes(sys_data_root(), &fr, &tot) != 0 || tot < 2 * LOW_SPACE || fr >= LOW_SPACE) return;
    char have[24], msg[64];
    sys_fmt_bytes(fr, have, sizeof(have));
    snprintf(msg, sizeof(msg), "Card almost full \xC2\xB7 %s free", have);
    shell_toast(ctx, msg, 1);
    warned = 1;
}

void sys_keys(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, const char *const *labels,
              const int *styles, int n, int sel) {
    kb_btn_t b[4];
    for (int i = 0; i < n && i < 4; ++i) b[i] = (kb_btn_t){labels[i], (kb_key_style_t)styles[i], 0};
    kb_buttons(r, app_font(ctx), app_theme(ctx), x, y, pn_key_h(), pn_key_px(), ui_console() ? 24 : 16, b, n < 4 ? n : 4, sel);
}

void sys_progress(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, int w,
                  long long done, long long total, int bytes) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    double frac = total > 0 ? (double)done / (double)total : 0.0;
    if (frac > 1.0) frac = 1.0;
    kb_progress(r, th, x, y, w, frac);
    char line[96], a[24], b[24];
    if (total <= 0) snprintf(line, sizeof(line), "Starting\xE2\x80\xA6");
    else if (bytes) {
        sys_fmt_bytes(done, a, sizeof(a));
        sys_fmt_bytes(total, b, sizeof(b));
        snprintf(line, sizeof(line), "%s of %s", a, b);
    } else snprintf(line, sizeof(line), "%lld of %lld files", done, total);
    int bp = pn_body_px(), ly = y + (ui_console() ? 44 : 40);
    font_draw_tnum(f, r, line, x, kb_ty(ly, bp), bp, FONT_MEDIUM, th->muted);
    char pc[16];
    snprintf(pc, sizeof(pc), "%d %%", (int)(frac * 100.0));
    font_draw_tnum_right(f, r, pc, x + w, kb_ty(ly, bp), bp, FONT_SEMIBOLD, th->text);
}
