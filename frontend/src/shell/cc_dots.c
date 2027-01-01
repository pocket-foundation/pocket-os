/* SPDX-License-Identifier: AGPL-3.0-only */
/* The Control Center in the new look, a full page: time, battery, two meters and the switches; the media card is at the right. */
#include "shell/shell_dots.h"
#include "domains/media/media_session.h"
#include "domains/settings/settings_net.h"
#include "core/art_job.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/moves.h"
#include "core/prefs.h"
#include "core/sys_hw.h"
#include "core/ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- where everything is ---- */

/* The items of a row, left to right. */
static int row_of(int row, int out[4]) {
    static const signed char it[4][4] = {{CC_VOL}, {CC_BRIGHT}, {CC_WIFI, CC_BT, CC_DND}, {CC_TIMER, CC_MODE, CC_SETTINGS, CC_ART}};
    static const int len[4] = {1, 1, 3, 3};
    int n = len[row] + (row == 3 && shell_art_cc_visible());
    for (int i = 0; i < n; ++i) out[i] = it[row][i];
    return n;
}

SDL_Rect cc_dots_rect(int it) {
    if (it == CC_VOL) return (SDL_Rect){6, 198, 628, 116};
    if (it == CC_BRIGHT) return (SDL_Rect){6, 326, 628, 116};
    for (int row = 2; row < 4; ++row) {
        int v[4], n = row_of(row, v), y = 454 + (row - 2) * 128;
        for (int i = 0; i < n; ++i) {
            if (v[i] != it) continue;
            if (n == 4) return (SDL_Rect){6 + i * 160, y, 148, 116};
            return i == 0 ? (SDL_Rect){6, y, 244, 116} : (SDL_Rect){262 + (i - 1) * 192, y, 180, 116};
        }
    }
    return (SDL_Rect){0, 0, 0, 0};
}

static int g_x = 128;   /* where Up and Down go straight on, across the wide rows */

int cc_dots_move(int sel, int dr, int dc) {
    int v[4], n = 0, row = 0, at = 0, best = 0;
    for (int r = 0; r < 4; ++r) { n = row_of(r, v); for (int i = 0; i < n; ++i) if (v[i] == sel) { row = r; at = i; } }
    n = row_of(row, v);
    SDL_Rect q = cc_dots_rect(sel);
    if (n > 1) g_x = q.x + q.w / 2;
    if (dc) {
        at += dc;
        if (at < 0 || at >= n) return sel;
        q = cc_dots_rect(v[at]);
        g_x = q.x + q.w / 2;
        return v[at];
    }
    n = row_of((row + dr + 4) % 4, v);
    for (int i = 1; i < n; ++i) {
        SDL_Rect a = cc_dots_rect(v[i]), b = cc_dots_rect(v[best]);
        if (abs(a.x + a.w / 2 - g_x) < abs(b.x + b.w / 2 - g_x)) best = i;
    }
    return v[best];
}

/* ---- drawing ---- */

static void header(const dk_t *k) {
    const theme_t *th = k->th;
    char s[64];
    int px = ui_px(22), batt = -1, chg = 0;
    float p = 8.6f;
    dk_tile(k, (SDL_Rect){6, 6, 404, 180});
    while (p > 5 && dots_clock_w(p) > 356) p -= 0.4f;
    dots_clock(k->r, MV_D_CC_H, 30, 28, p, th->text);
    dots_date(s, sizeof(s));
    font_draw_ellipsis(k->f, k->r, s, 30, kb_ty(150, px), 356, px, FONT_MEDIUM, th->muted);
    dk_tile(k, (SDL_Rect){422, 6, 212, 180});
    sys_hw_get_battery(&batt, &chg);
    if (batt < 0) return;
    int low = batt <= KB_BATTERY_LOW && !chg, n = (batt * 24 + 50) / 100;
    snprintf(s, sizeof(s), "%d%%", batt);
    dots_text(k->r, s, 440, 28, 6, th->text, DOTS_LEFT);
    dots_field(k->r, 438, 100, 12, 2, n < 1 ? 1 : n, 15, 0.8f, low ? th->danger : th->text, th->track);
    font_draw_ellipsis(k->f, k->r, chg ? "Charging" : low ? "Battery low" : "Battery", 440, kb_ty(153, ui_px(19)), 180, ui_px(19), FONT_MEDIUM, low ? th->danger_ink : th->muted);
}

/* Under what a tile says: the chosen fill, lit grey while it is on, else its own. */
static void ground(const dk_t *k, SDL_Rect q, int on, int foc) {
    if (kb_row_focused(foc)) kb_focus_row(k->r, k->th, q.x, q.y, q.w, q.h);
    else draw_rrect(k->r, q.x, q.y, q.w, q.h, DK_R, on ? DOTS_ON : k->th->surface);
}

static void meter(const dk_t *k, int it, SDL_Rect q, const char *pic, const char *label, int value, int max, int mute, int foc) {
    const theme_t *th = k->th;
    SDL_Color fg = kb_row_fg(th, foc), off = kb_row_focused(foc) ? DOTS_FOC_OFF : th->track;
    int n = max > 0 ? (value * 24 + max / 2) / max : 0, px = ui_px(19), x = q.x + 108, y = q.y + 16;
    char s[16];
    if (value > 0 && n < 1) n = 1;
    if (n > 24) n = 24;
    ground(k, q, 0, foc);
    dots_pic(k->r, pic, q.x + 54, q.y + 58, 4.2f, fg, DOTS_CENTER);
    if (mv_meter(k->r, it == CC_VOL ? MV_M_VOL : MV_M_BRIGHT, &(mv_meter_t){x, y, 24, 4, 14.8f, 0.8f, fg, fg, off, 24}, n, 100)) max = 0;
    else if (n > 0) dots_field(k->r, x, y, n, 4, n * 4, 14.8f, 0.8f, fg, fg);
    if (max && n < 24) dots_field(k->r, x + (int)((float)n * 14.8f + 0.5f), y, 24 - n, 4, 0, 14.8f, 0.8f, off, off);
    font_draw(k->f, k->r, label, x + 2, kb_ty(q.y + 94, px), px, FONT_SEMIBOLD, fg);
    if (mute) { dots_text(k->r, "Muted", q.x + q.w - 16, q.y + 42, 3, fg, DOTS_RIGHT); return; }
    snprintf(s, sizeof(s), "%d", value);
    dots_text(k->r, s, q.x + q.w - 18, q.y + 36, 4.4f, fg, DOTS_RIGHT);
}

/* A switch: picture, "On" at the right, name and state under them. Lit grey while it is on. */
static void tile(const dk_t *k, SDL_Rect q, const char *pic, const char *label, const char *word, const char *state, int on, int usable, int foc) {
    const theme_t *th = k->th;
    int f = kb_row_focused(foc), lp = ui_px(19), sp = ui_px(18), w = q.w - 30;
    SDL_Color fg = usable ? kb_row_fg(th, foc) : kb_row_muted(th, foc), mu = f ? th->inv_muted : on ? th->text : th->muted;
    ground(k, q, on, foc);
    dots_pic(k->r, pic, q.x + 16, q.y + 32, 3, fg, DOTS_LEFT);
    if (word) font_draw_right(k->f, k->r, word, q.x + q.w - 16, kb_ty(q.y + 28, sp), sp, FONT_MEDIUM, mu);
    while (lp > 16 && font_measure(k->f, label, lp, FONT_SEMIBOLD) > w) --lp;
    font_draw_ellipsis(k->f, k->r, label, q.x + 16, kb_ty(q.y + 68, lp), w, lp, FONT_SEMIBOLD, fg);
    if (state && state[0]) font_draw_ellipsis(k->f, k->r, state, q.x + 16, kb_ty(q.y + 94, sp), w, sp, FONT_MEDIUM, mu);
}

static const char *more(const char *s) { return !strcmp(s, "Off") || !strcmp(s, "On") ? "" : s; }

typedef struct { dk_t k; app_ctx_t *ctx; } pen_t;

static void one(void *ud, int it, SDL_Rect q, int foc) {
    const pen_t *p = ud;
    const dk_t *k = &p->k;
    const audio_mixer_t *mx = media_mixer_get();
    int net = settings_net_available(), on, n;
    char st[32] = "";
    switch (it) {
    case CC_VOL: on = sys_hw_speaker_muted(); meter(k, it, q, on || mx->master_vol == 0 ? "mute" : "loud", "Volume", mx->master_vol, mx->max_vol > 0 ? mx->max_vol : 100, on, foc); break;
    case CC_BRIGHT: meter(k, it, q, "sun", "Brightness", p->ctx->brightness, 100, 0, foc); break;
    case CC_WIFI: on = net && settings_net_radio_on(1); tile(k, q, "wifi", "Wi-Fi", net ? on ? "On" : "Off" : NULL, more(settings_net_wifi_tile()), on, net, foc); break;
    case CC_BT: on = net && settings_net_radio_on(0); tile(k, q, "ear", "Bluetooth", net ? on ? "On" : "Off" : NULL, more(settings_net_bt_tile()), on, net, foc); break;
    case CC_DND:
        on = prefs_get()->dnd;
        if ((n = notify_count()) > 0) snprintf(st, sizeof(st), "%d kept", n);
        tile(k, q, "moon", "Do not disturb", on ? "On" : "Off", st, on, 1, foc);
        break;
    case CC_TIMER: on = sleep_timer_left_s() >= 0; sleep_timer_label(st, sizeof(st)); tile(k, q, "glass", "Sleep timer", on ? "On" : "Off", more(st), on, 1, foc); break;
    case CC_MODE: tile(k, q, "half", "Mode", NULL, prefs_get()->ui_light ? "Light" : "Dark", 0, 1, foc); break;
    case CC_SETTINGS: tile(k, q, "knobs", "Settings", NULL, shell_art_cc_visible() ? "" : "Everything else", 0, 1, foc); break;
    default:
        n = art_job_percent();
        snprintf(st, sizeof(st), "%d%%", n < 0 ? 0 : n);
        tile(k, q, "pict", art_job_details_only() ? "Details" : "Covers", st, art_job_running() ? "Running" : "Paused", 0, 1, foc);
    }
}

void cc_dots_draw(app_ctx_t *ctx, SDL_Renderer *r) {
    static mv_flow_t fill;
    pen_t p = {{r, ctx->font, app_theme(ctx)}, ctx};
    int sel = ctx->quick_sel, side = mv_act() == ACT_LEFT || mv_act() == ACT_RIGHT;
    mv_flow_see(&fill, sel, mv_act(), !side || (sel != CC_VOL && sel != CC_BRIGHT));   /* there the sides change the level */
    header(&p.k);
    ctx->brightness = sys_hw_get_brightness();
    for (int it = 0; it < CC_SHOWN; ++it) { SDL_Rect q = cc_dots_rect(it); if (q.w > 0) mv_flow_tile(r, &fill, it, q, one, &p); }
}

/* ---- notifications ---- */

void cc_dots_notes(app_ctx_t *ctx, SDL_Renderer *r) {
    static int first;
    dk_t k = {r, ctx->font, app_theme(ctx)};
    int n = notify_count(), h = ui_px(62), vis = ui_rows_fit(614, h, 3), sel = ctx->notif_sel;
    if (!n) { dk_empty(&k, (SDL_Rect){6, 6, 1012, 692}, "parcel", "No notifications", "What arrives while you are busy is kept here."); return; }
    dk_head(&k, "Notifications", prefs_get()->dnd ? "Do not disturb is on" : NULL);
    ui_scroll_follow(&first, sel, vis, n);
    for (int i = first; i < n && i < first + vis; ++i) {
        char when[24];
        int err, quiet;
        const char *msg = notify_at(i, when, sizeof(when), &err, &quiet);
        dk_row(&k, (SDL_Rect){12, 84 + (i - first) * (h + 3), 1000, h}, &(dk_row_t){.label = msg, .value = when, .danger = err}, i == sel, i == n - 1 || i == first + vis - 1);
    }
}
