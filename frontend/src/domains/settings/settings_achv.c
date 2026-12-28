/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings › games & apps › RetroAchievements: signing in and out, what waits to be sent, the message
 * while playing (docs/ux/achievements.md). The password lives only here until it was sent once. */
#include "domains/settings/settings_sys.h"
#include "domains/settings/settings_ctrl.h"
#include "core/achv_account.h"
#include "core/achv_net.h"
#include "core/fsx.h"
#include "core/osk.h"
#include "core/sys_hw.h"

#include <stdio.h>
#include <string.h>

enum { IN_USER, IN_PASS, IN_GO, IN_ROWS };                      /* before signing in */
enum { ME_NAME, ME_POINTS, ME_WAIT, ME_CARD, ME_OUT, ME_ROWS }; /* signed in */

static int  g_sel, g_osk = -1, g_sure, g_wait;   /* g_osk: the field being typed; g_sure: sign out was pressed once */
static char g_user[64], g_pw[96], g_err[96];

static int signed_in(void) { achv_acc_t a = achv_acc(); return a.user[0] && !a.old; }
static int rows(int *v) {   /* what the page shows, from the top */
    int n = 0;
    if (!signed_in()) { v[n++] = IN_USER; v[n++] = IN_PASS; v[n++] = IN_GO; return n; }
    v[n++] = ME_NAME; v[n++] = ME_POINTS;
    if (g_wait > 0) v[n++] = ME_WAIT;
    v[n++] = ME_CARD; v[n++] = ME_OUT;
    return n;
}
static int now_on(void) { int v[ME_ROWS], n = rows(v); if (g_sel >= n) g_sel = n - 1; return v[g_sel]; }

static void fresh(void) {
    int v[ME_ROWS], n = rows(v);
    g_wait = achv_unsent_count();
    g_sure = 0; g_sel = 0;
    for (int i = 0; signed_in() && i < n; ++i) if (v[i] == ME_CARD) g_sel = i + (g_wait > 0 && n < ME_ROWS);
}

void acc_open(void) {
    achv_acc_t a = achv_acc();
    str_copy(g_user, sizeof(g_user), a.user);
    g_pw[0] = '\0'; g_osk = -1;
    snprintf(g_err, sizeof(g_err), "%s", a.old ? "The site asks for your password again." : "");
    fresh();
    achv_send_waiting();
}

static void type(int field) {
    osk_cfg_t c = {.title = field == IN_USER ? "User name" : "Password", .placeholder = field == IN_USER ? "Your name at retroachievements.org" : "Your password there",
                   .submit = "Done", .password = field == IN_PASS, .maxlen = field == IN_USER ? 40 : 80, .minlen = 1};
    osk_open_cfg(&c, field == IN_USER ? g_user : "", NULL, 0);
    g_osk = field;
}

static void typed(input_action_t act) {
    osk_event_t e = osk_action(act);
    if (e == OSK_NONE) return;
    if (e == OSK_SUBMIT) {
        if (g_osk == IN_USER) str_copy(g_user, sizeof(g_user), osk_text());
        else str_copy(g_pw, sizeof(g_pw), osk_text());
        g_err[0] = '\0';
        g_sel = g_osk + 1;
    }
    osk_reset();
    g_osk = -1;
}

static void go(app_ctx_t *ctx) {
    if (!g_user[0] || !g_pw[0]) { shell_toast(ctx, !g_user[0] ? "Enter your user name first" : "Enter your password first", 0); g_sel = g_user[0] ? IN_PASS : IN_USER; return; }
    g_err[0] = '\0';
    if (achv_login(g_user, g_pw) != 0) snprintf(g_err, sizeof(g_err), "Still busy. Try again in a moment.");
}

int acc_on_action(app_ctx_t *ctx, input_action_t act) {
    int v[ME_ROWS], n = rows(v);
    if (g_osk >= 0) { typed(act); return 1; }
    if (achv_login_busy()) return 1;
    if (act == ACT_BACK) {
        if (g_sure) { g_sure = 0; return 1; }
        memset(g_pw, 0, sizeof(g_pw));
        return 0;
    }
    if (act == ACT_UP || act == ACT_DOWN) { g_sure = 0; g_sel = (g_sel + (act == ACT_DOWN ? 1 : n - 1)) % n; return 1; }
    int on = now_on();
    if (!signed_in()) {
        if (act == ACT_CONFIRM) { if (on == IN_GO) go(ctx); else type(on); }
        return 1;
    }
    if (on == ME_CARD && (act == ACT_CONFIRM || act == ACT_LEFT || act == ACT_RIGHT)) achv_acc_quiet(!achv_acc().quiet);
    else if (on == ME_WAIT && act == ACT_CONFIRM) { achv_send_waiting(); shell_toast(ctx, sys_hw_wifi_state() > 0 ? "Sending\xE2\x80\xA6" : "Not connected to Wi-Fi", 0); }
    else if (on == ME_OUT && act == ACT_CONFIRM) {
        if (!g_sure) { g_sure = 1; return 1; }
        achv_acc_forget();
        g_user[0] = '\0';
        fresh();
        shell_toast(ctx, "Signed out", 0);
    }
    return 1;
}

void acc_tick(app_ctx_t *ctx, int shown) {
    char err[96];
    if (achv_login_done(err, sizeof(err))) {
        memset(g_pw, 0, sizeof(g_pw));
        str_copy(g_err, sizeof(g_err), err);
        if (err[0]) g_sel = IN_PASS;
        else { fresh(); shell_toast(ctx, "Signed in", 0); }
    }
    if (shown && signed_in() && g_osk < 0) {   /* the row goes when all of it was sent */
        int on = now_on(), w = achv_unsent_count(), v[ME_ROWS];
        if ((w > 0) != (g_wait > 0)) { g_wait = w; int n = rows(v); for (int i = 0; i < n; ++i) if (v[i] == (on == ME_WAIT ? ME_CARD : on)) g_sel = i; }
        g_wait = w;
    }
}

static void grouped(int n, char *out, size_t cap) {   /* 1,240 */
    if (n >= 1000000) snprintf(out, cap, "%d,%03d,%03d", n / 1000000, n / 1000 % 1000, n % 1000);
    else if (n >= 1000) snprintf(out, cap, "%d,%03d", n / 1000, n % 1000);
    else snprintf(out, cap, "%d", n);
}

void acc_render(app_ctx_t *ctx, SDL_Renderer *r) {
    achv_acc_t a = achv_acc();
    const theme_t *th = app_theme(ctx);
    int v[ME_ROWS], n = rows(v), in = signed_in(), bp = pn_body_px(), foot = PNL_Y + PNL_H - 2 * pn_line(bp) - 18, h = PNL_ROW_H, pitch = PNL_PITCH;
    if (PNL_LIST_Y + n * pitch > foot) { pitch = (foot - PNL_LIST_Y) / n; h = pitch - 6; }
    char num[24], wait[16];
    grouped(a.points, num, sizeof(num));
    snprintf(wait, sizeof(wait), "%d", g_wait);
    if (g_osk >= 0) kb_focus_suppress(1);
    ctrl_panel(ctx, r, "RetroAchievements", NULL);
    for (int i = 0; i < n; ++i) {
        int y = PNL_LIST_Y + i * pitch, foc = i == g_sel;
        if (!in && v[i] == IN_GO) {
            const char *t = achv_login_busy() ? "Signing in\xE2\x80\xA6" : "Sign in";
            SDL_Color lg = kb_key(r, th, PNL_X + 12, y + 4, PNL_W - 24, h - 4, KEY_PRI, foc);
            font_draw_center(app_font(ctx), r, t, PNL_X + PNL_W / 2, kb_ty(y + 4 + (h - 4) / 2, pn_label_px()), pn_label_px(), FONT_SEMIBOLD, lg);
            continue;
        }
        if (in && v[i] == ME_OUT && g_sure) {
            SDL_Color lg = kb_armed_row(r, th, PNL_X + 12, y, PNL_W - 24, h, foc);
            font_draw_center(app_font(ctx), r, ui_ab("Press A again to sign out"), PNL_X + PNL_W / 2, kb_ty(y + h / 2, pn_label_px()), pn_label_px(), FONT_SEMIBOLD, lg);
            continue;
        }
        ctrl_row_t row = {0};
        if (!in) row = v[i] == IN_USER ? (ctrl_row_t){"User name", NULL, g_user[0] ? g_user : "Enter", 2, 0, 0}
                                       : (ctrl_row_t){"Password", NULL, g_pw[0] ? "\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2" : "Enter", 2, 0, 0};
        else switch (v[i]) {
        case ME_NAME:   row = (ctrl_row_t){"Signed in as", NULL, a.user, 3, 0, 0}; break;
        case ME_POINTS: row = (ctrl_row_t){"Points", NULL, num, 3, 0, 0}; break;
        case ME_WAIT:   row = (ctrl_row_t){"Not sent yet", NULL, wait, 2, 0, 0}; break;
        case ME_CARD:   row = (ctrl_row_t){"Message while playing", NULL, NULL, 1, !a.quiet, 0}; break;
        default:        row = (ctrl_row_t){"Sign out", NULL, NULL, 2, 0, 1}; break;
        }
        ctrl_row_h(ctx, r, y, h, &row, foc);
    }
    const char *help = g_err[0] && !in ? g_err : in ? "Needs Wi-Fi when a game starts. What you unlock later without Wi-Fi is sent the next time."
                     : "Make a free account at retroachievements.org. Save states, rewind and cheats keep working (casual mode).";
    font_draw_wrapped(app_font(ctx), r, help, PNL_X + 32, foot + 4, PNL_W - 64, bp, pn_line(bp), FONT_MEDIUM, g_err[0] && !in ? th->danger_ink : th->muted);
    if (g_osk >= 0) { kb_focus_suppress(0); osk_draw(ctx, r); }
}

const char *acc_hint(void) {
    if (g_osk >= 0) return osk_hint();
    if (achv_login_busy()) return "";
    int on = now_on();
    if (!signed_in()) return on == IN_GO ? "[A] Sign In  [B] Back" : "[A] Edit  [B] Back";
    return on == ME_CARD ? "[A] Change  [B] Back" : on == ME_WAIT ? "[A] Send Now  [B] Back" : on == ME_OUT ? "[A] Sign Out  [B] Back" : "[B] Back";
}

const char *acc_summary(void) {
    static char u[64];
    achv_acc_t a = achv_acc();
    str_copy(u, sizeof(u), a.user[0] ? a.old ? "Sign in again" : a.user : "Not signed in");
    return u;
}
