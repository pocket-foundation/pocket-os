/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings -> buttons -> calibrate sticks (REQ §5.6; per-unit drift,
 * docs/brick-pro-reference-audit.md). Live view of both Hall sticks, a
 * deadzone setting, and a guided calibration: hold still (centre, 1.5 s
 * average), then roll each stick round its edge until all 8 directions are
 * reached (min / max per axis). Saved to sticks.conf; pocket-inputd reloads it
 * on SIGHUP. Raw values come straight from the sticks (plat_stick_read), and only while this
 * panel is open. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_ctrl.h"
#include "domains/settings/ctrl_conf.h"
#include "core/ui.h"
#include "core/dev_mode.h"
#include "core/idle.h"
#include "core/kb.h"
#include "core/sys_hw.h"
#include "platform/platform.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

enum { ST_VIEW = 0, ST_CENTER, ST_ROTATE };
enum { R_DZ = 0, R_CAL, R_RESET, R_COUNT };
#define CENTER_MS 1500u
#define DISP (disp_size())
#define ROWS_Y (rows_y())   /* the three rows sit under the two stick windows */

/* Modern: 220 px windows, rows at 440. Console: the three taller rows sit at
 * the panel bottom and the windows shrink to what is left above them. */
static int rows_y(void) { return ui_console() ? PNL_Y + PNL_H - 3 * PNL_PITCH - 6 + PNL_PITCH - PNL_ROW_H : 440; }
static int disp_size(void) {
    if (!ui_console()) return 220;
    int d = rows_y() - 2 * pn_sub_px() - 28 - (PNL_Y + 76);
    return d > 220 ? 220 : d;
}

static ctrl_stick_t g_cal[2];
static int    g_fd = -2;          /* -2 not opened, -1 none */
static int    g_raw[2][2];
static int    g_state, g_sel;
static Uint32 g_t0;
static long   g_sum[2][2];
static int    g_n;
static int    g_min[2][2], g_max[2][2], g_mask[2];
static int    g_poke[2][2];
static const char *g_msg;

static int read_raw(int s, int *x, int *y) {
    if (g_fd < 0) return -1;
    if (plat_stick_read(g_fd, s, x, y) != 0) return -1;
    if (*x > CTRL_RAW_MAX) *x = CTRL_RAW_MAX;
    if (*y > CTRL_RAW_MAX) *y = CTRL_RAW_MAX;
    return 0;
}

static void sample(void) {
    if (g_fd == -2) g_fd = (sys_hw_is_handheld() && !dev_snapshot_active()) ? plat_stick_open() : -1;
    for (int s = 0; s < 2; ++s) {
        int x, y;
        /* The stick chips now and then NAK a read while the stick moves ("incomplete
         * xfer" in dmesg): retry once, then keep the last reading. Never fall back to
         * the centre (the dot and the calibration would jump to the middle). */
        if (read_raw(s, &x, &y) == 0 || read_raw(s, &x, &y) == 0) { g_raw[s][0] = x; g_raw[s][1] = y; }
        else if (dev_snapshot_active()) { g_raw[s][0] = s ? 2060 : 1380; g_raw[s][1] = s ? 2036 : 1240; }   /* demo */
        else if (!g_raw[s][0] && !g_raw[s][1]) { g_raw[s][0] = g_raw[s][1] = 2048; }   /* nothing read yet */
        if (abs(g_raw[s][0] - g_poke[s][0]) + abs(g_raw[s][1] - g_poke[s][1]) > 200) {   /* sticks count as use */
            g_poke[s][0] = g_raw[s][0]; g_poke[s][1] = g_raw[s][1];
            idle_poke();
        }
    }
}

void sticks_open(void) {
    ctrl_sticks_load(g_cal);
    g_state = ST_VIEW;
    g_sel = 0;
    g_msg = NULL;
}

static void save(app_ctx_t *ctx) {
    if (ctrl_sticks_save(g_cal) == 0) ctrl_notify_inputd();
    else if (!dev_snapshot_active()) shell_toast(ctx, "Couldn't save the calibration", 1);
}

static int sector(int s) {   /* 0..7 around the edge, -1 near the middle */
    float dx = (float)(g_raw[s][0] - g_cal[s].cx), dy = (float)(g_raw[s][1] - g_cal[s].cy);
    if (sqrtf(dx * dx + dy * dy) < 0.75f * (float)CTRL_TRAVEL) return -1;   /* travel is ~950: 1200 lit only the diagonals */
    int k = (int)lroundf(atan2f(dy, dx) / 0.785398f);
    return (k + 8) % 8;
}

static void step(app_ctx_t *ctx) {
    if (g_state == ST_CENTER) {
        for (int s = 0; s < 2; ++s) { g_sum[s][0] += g_raw[s][0]; g_sum[s][1] += g_raw[s][1]; }
        ++g_n;
        if (SDL_GetTicks() - g_t0 < CENTER_MS) return;
        for (int s = 0; s < 2; ++s) {
            g_cal[s].cx = (int)(g_sum[s][0] / g_n);
            g_cal[s].cy = (int)(g_sum[s][1] / g_n);
            g_min[s][0] = g_max[s][0] = g_cal[s].cx;
            g_min[s][1] = g_max[s][1] = g_cal[s].cy;
            g_mask[s] = 0;
        }
        g_state = ST_ROTATE;
    } else if (g_state == ST_ROTATE) {
        for (int s = 0; s < 2; ++s) {
            for (int a = 0; a < 2; ++a) {
                if (g_raw[s][a] < g_min[s][a]) g_min[s][a] = g_raw[s][a];
                if (g_raw[s][a] > g_max[s][a]) g_max[s][a] = g_raw[s][a];
            }
            int k = sector(s);
            if (k >= 0) g_mask[s] |= 1 << k;
        }
    }
    (void)ctx;
}

static int finish(app_ctx_t *ctx) {
    if (g_mask[0] != 0xFF || g_mask[1] != 0xFF) { g_msg = "Keep rolling both sticks round the edge."; return 0; }
    for (int s = 0; s < 2; ++s) {
        ctrl_stick_t c = g_cal[s];
        c.minx = g_min[s][0]; c.maxx = g_max[s][0]; c.miny = g_min[s][1]; c.maxy = g_max[s][1];
        if (c.maxx - c.minx < 1024 || c.maxy - c.miny < 1024) { g_msg = "That range is too small. Try again."; return 0; }
        g_cal[s] = c;
    }
    save(ctx);
    shell_toast(ctx, "Sticks calibrated", 0);
    return 1;
}

int sticks_on_action(app_ctx_t *ctx, input_action_t act) {
    g_msg = NULL;
    if (g_state != ST_VIEW) {
        if (act == ACT_BACK || act == ACT_QUICK) { ctrl_sticks_load(g_cal); g_state = ST_VIEW; }
        else if (act == ACT_CONFIRM && g_state == ST_ROTATE && finish(ctx)) g_state = ST_VIEW;
        return 1;
    }
    if (act == ACT_BACK || act == ACT_QUICK) {
        if (g_fd >= 0) close(g_fd);
        g_fd = -2;
        return 0;
    }
    if (act == ACT_UP && g_sel > 0) --g_sel;
    else if (act == ACT_DOWN && g_sel < R_COUNT - 1) ++g_sel;
    else if (g_sel == R_DZ && (act == ACT_LEFT || act == ACT_RIGHT)) {
        /* One 1 % step per press: a held D-pad repeats ~11-22 times a second,
         * which swept the whole range in under 2 s. Held = ~3 steps a second. */
        static Uint32 last;
        Uint32 now = SDL_GetTicks();
        if (last && now - last < 300) return 1;
        last = now;
        int dz = g_cal[0].dz + (act == ACT_RIGHT ? CTRL_DZ_STEP : -CTRL_DZ_STEP);
        if (dz < CTRL_DZ_MIN || dz > CTRL_DZ_MAX) return 1;
        g_cal[0].dz = g_cal[1].dz = dz;
        save(ctx);
    } else if (act == ACT_CONFIRM && g_sel == R_CAL) {
        g_state = ST_CENTER;
        g_t0 = SDL_GetTicks();
        g_sum[0][0] = g_sum[0][1] = g_sum[1][0] = g_sum[1][1] = 0;
        g_n = 0;
    } else if (act == ACT_CONFIRM && g_sel == R_RESET) {
        ctrl_stick_default(&g_cal[0]);
        ctrl_stick_default(&g_cal[1]);
        save(ctx);
        shell_toast(ctx, "Factory calibration restored", 0);
    }
    return 1;
}

static void stick_view(app_ctx_t *ctx, SDL_Renderer *r, int s, int x, int y) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    kb_display(r, th, x, y, DISP, DISP);
    int cx = x + DISP / 2, cy = y + DISP / 2, rad = DISP * 86 / 220;
    draw_disc(r, cx, cy, rad * 2, th->display_line);
    int dzd = (int)(rad * 2 * (float)g_cal[s].dz / 2047.5f);
    if (dzd > 4) draw_disc(r, cx, cy, dzd, th->display_muted);
    if (g_state == ST_ROTATE)
        for (int k = 0; k < 8; ++k) {
            float a = (float)k * 0.785398f;
            draw_disc(r, cx + (int)lroundf(cosf(a) * (rad + rad / 6)), cy + (int)lroundf(sinf(a) * (rad + rad / 6)), rad > 70 ? 12 : 10,
                      (g_mask[s] >> k) & 1 ? th->display_ink : th->display_line);
        }
    float ox, oy;
    ctrl_stick_scale(&g_cal[s], g_raw[s][0], g_raw[s][1], &ox, &oy);
    if (g_state != ST_VIEW) {   /* calibrating: the raw reading against the stick's real travel */
        int c0 = g_state == ST_ROTATE ? g_cal[s].cx : 2048, c1 = g_state == ST_ROTATE ? g_cal[s].cy : 2048;
        ox = -(float)(g_raw[s][0] - c0) / (float)CTRL_TRAVEL;
        oy = -(float)(g_raw[s][1] - c1) / (float)CTRL_TRAVEL;
        float m = sqrtf(ox * ox + oy * oy);
        if (m > 1.0f) { ox /= m; oy /= m; }
    }
    draw_disc(r, cx + (int)lroundf(ox * rad), cy + (int)lroundf(oy * rad), rad > 70 ? 24 : 20, th->display_ink);
    char v[48];
    int con = ui_console(), lp = con ? pn_sub_px() : 18, vp = pn_sub_px();
    int l1 = y + DISP + (con ? lp * 3 / 4 + 4 : 22), l2 = con ? l1 + lp + 8 : y + DISP + 48;
    font_draw_center(f, r, s ? "Right stick" : "Left stick", cx, kb_ty(l1, lp), lp, FONT_SEMIBOLD, th->text);
    if (g_state == ST_VIEW) snprintf(v, sizeof(v), "X %+.2f   y %+.2f", ox, -oy);
    else snprintf(v, sizeof(v), "Raw %d, %d", g_raw[s][0], g_raw[s][1]);
    font_draw_tnum(f, r, v, cx - font_measure_tnum(f, v, vp, FONT_MEDIUM) / 2, kb_ty(l2, vp), vp,
                   FONT_MEDIUM, th->muted);
}

void sticks_render(app_ctx_t *ctx, SDL_Renderer *r) {
    sample();
    step(ctx);
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    ctrl_panel(ctx, r, "Calibrate sticks", g_fd >= 0 || dev_snapshot_active() ? "Live" : "Live view needs the handheld");
    int y = PNL_Y + (ui_console() ? 76 : 64), gap = 140, x0 = PNL_X + (PNL_W - DISP * 2 - gap) / 2;
    stick_view(ctx, r, 0, x0, y);
    stick_view(ctx, r, 1, x0 + DISP + gap, y);
    int ty = ROWS_Y, hp = ui_console() ? pn_title_px() : 24, bp = pn_body_px(), sy = ui_console() ? 88 : 78;
    if (g_state == ST_CENTER) {
        Uint32 el = SDL_GetTicks() - g_t0;
        font_draw_center(f, r, "Let go of both sticks", PNL_X + PNL_W / 2, kb_ty(ty + 40, hp), hp, FONT_SEMIBOLD, th->text);
        font_draw_center(f, r, "Measuring the centre\xE2\x80\xA6", PNL_X + PNL_W / 2, kb_ty(ty + sy, bp), bp, FONT_MEDIUM, th->muted);
        kb_progress(r, th, PNL_X + 260, ty + sy + 32, PNL_W - 520, el >= CENTER_MS ? 1.0 : (double)el / CENTER_MS);
        return;
    }
    if (g_state == ST_ROTATE) {
        char done[64];
        snprintf(done, sizeof(done), "Left %d of 8 \xC2\xB7 right %d of 8 directions",
                 __builtin_popcount((unsigned)g_mask[0]), __builtin_popcount((unsigned)g_mask[1]));
        font_draw_center(f, r, "Roll both sticks round the edge a few times", PNL_X + PNL_W / 2, kb_ty(ty + 40, hp), hp,
                         FONT_SEMIBOLD, th->text);
        font_draw_center(f, r, done, PNL_X + PNL_W / 2, kb_ty(ty + sy, bp), bp, FONT_MEDIUM, th->muted);
        ctrl_footer(ctx, r, g_msg ? g_msg : ui_ab("Press A when every dot is lit."), g_msg != NULL);
        return;
    }
    char dz[16];
    snprintf(dz, sizeof(dz), "%d%%", (g_cal[0].dz * 100 + 1024) / 2048);
    ctrl_row_t rows[R_COUNT] = {
        {"Deadzone", "Bigger stops drift, smaller reacts sooner", dz, 0, 0, 0},
        {"Calibrate", "Centre, then the full range of both sticks", NULL, 2, 0, 0},
        {"Reset calibration", "Factory centre and range, 7% deadzone", NULL, 2, 0, 0},
    };
    for (int i = 0; i < R_COUNT; ++i) ctrl_row_at(ctx, r, ROWS_Y + i * PNL_PITCH, &rows[i], i == g_sel);
}

const char *sticks_hint(void) {
    if (g_state == ST_CENTER) return "[B] Cancel";
    if (g_state == ST_ROTATE) return "[A] Done  [B] Cancel";
    if (g_sel == R_DZ) return "[Up/Down] Choose  [Left/Right] Change  [B] Back";
    return g_sel == R_CAL ? "[Up/Down] Choose  [A] Start  [B] Back" : "[Up/Down] Choose  [A] Reset  [B] Back";
}
