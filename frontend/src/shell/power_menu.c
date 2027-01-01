/* SPDX-License-Identifier: AGPL-3.0-only */
/* Power dialog: the power button held 1.2 s (docs/ux/03-system-flows-and-states.md
 * "Power key"), and the Control Center's restart / power off keys. A shell
 * modal over any screen, the lock screen included: a running game pauses into
 * its drawer and a playing video pauses first. It is the shared destructive
 * confirmation (settings > clear history, recent activity > clear): the same
 * panel in the same place, the keys bottom left with cancel first and focused.
 * Held power: cancel, sleep (the only way to suspend), restart, power off. From the Control Center: cancel and
 * the one action asked for, and cancel goes back to the Control Center.
 * The same dialog says that the card can't be read (pmenu_card, first_boot.c).
 * A running backup is never stopped without asking: shell_ask_backup(), also for
 * PortMaster games, which end this program (games_ports.c).
 * D-pad moves (Left/Right or Up/Down), A confirms, B cancels. While it is open
 * the power button never sleeps: a short press closes it like cancel, another
 * hold leaves it as it is. Cancel restores nothing more: a paused game stays in
 * its pause drawer, a paused video stays paused. */
#include "shell/shell_dots.h"
#include "core/kb.h"
#include "core/sfx.h"
#include "core/ui.h"
#include "core/kb_form.h"
#include "domains/games/game_overlay_screen.h"
#include "domains/media/media_session.h"
#include "domains/settings/settings_screen.h"

#include <stdio.h>

enum { PM_CANCEL = 0, PM_SLEEP, PM_RESTART, PM_OFF, PM_KEEP, PM_STOP };

static int g_card;           /* the "card can't be read" message: go on, restart, power off */
static int g_open, g_sel, g_n, g_keys[4];
static int g_cc_item = -1;   /* opened from this Control Center key: cancel goes back to it */

static const char *g_yes;                /* "a backup is still running": the label of its second key */
static void (*g_go)(app_ctx_t *ctx);     /* and what that key goes on with */

int pmenu_open(void) { return g_open; }

static void show(app_ctx_t *ctx, int kind) {
    if (g_open || shell_power_pending() || shell_sleep_pending()) return;   /* a second hold changes nothing */
    if (game_overlay_playing()) game_overlay_pause();   /* the direct game path would draw over it */
    if (media_session_video_active() && media_session_now_playing()) media_video_toggle();
    ctx->quick_open = 0;
    ctx->notif_open = 0;
    switcher_close();
    g_card = 0;
    g_go = NULL;
    g_n = 0;
    g_keys[g_n++] = PM_CANCEL;
    if (kind == SHELL_POWER_NONE) g_keys[g_n++] = PM_SLEEP;
    if (kind != SHELL_POWER_OFF) g_keys[g_n++] = PM_RESTART;
    if (kind != SHELL_POWER_RESTART) g_keys[g_n++] = PM_OFF;
    g_open = 1;
    g_sel = 0;   /* safe default: cancel, never the destructive key */
    fprintf(stderr, "[PocketOS] power dialog\n");
}

void pmenu_show(app_ctx_t *ctx) {
    g_cc_item = -1;
    show(ctx, SHELL_POWER_NONE);
}

void pmenu_confirm(app_ctx_t *ctx, int kind) {
    show(ctx, kind);
    g_cc_item = g_open ? (kind == SHELL_POWER_RESTART ? CC_RESTART : CC_POWER) : -1;
}

void pmenu_card(app_ctx_t *ctx) {
    pmenu_show(ctx);
    if (!g_open) return;
    g_card = 1;
    g_n = 0;
    g_keys[g_n++] = PM_RESTART;
    g_keys[g_n++] = PM_OFF;
    g_keys[g_n++] = PM_CANCEL;
}

int shell_ask_backup(app_ctx_t *ctx, const char *yes, void (*go)(app_ctx_t *ctx)) {
    if (!settings_backup_running() || shell_power_pending() || shell_sleep_pending()) return 0;
    g_open = 0;
    pmenu_show(ctx);
    g_yes = yes;
    g_go = go;
    g_n = 0;
    g_keys[g_n++] = PM_KEEP;
    g_keys[g_n++] = PM_STOP;
    return 1;
}

static void restart_now(app_ctx_t *ctx) { shell_power_request(ctx, SHELL_POWER_RESTART); }
static void off_now(app_ctx_t *ctx) { shell_power_request(ctx, SHELL_POWER_OFF); }

void pmenu_close(void) { g_open = 0; }

void pmenu_action(app_ctx_t *ctx, input_action_t act) {
    if (act == ACT_LEFT || act == ACT_UP) {
        if (g_sel > 0) { --g_sel; sfx_play(SFX_NAVIGATE); }
    } else if (act == ACT_RIGHT || act == ACT_DOWN) {
        if (g_sel < g_n - 1) { ++g_sel; sfx_play(SFX_NAVIGATE); }
    } else if (act == ACT_BACK || (act == ACT_CONFIRM && (g_keys[g_sel] == PM_CANCEL || g_keys[g_sel] == PM_KEEP))) {
        sfx_play(SFX_BACK);
        g_open = 0;
        if (g_cc_item >= 0 && !lock_active()) { cc_open(ctx); ctx->quick_sel = g_cc_item; }   /* back where it was asked */
    } else if (act == ACT_CONFIRM && g_keys[g_sel] == PM_SLEEP) {
        sfx_play(SFX_CONFIRM);
        g_open = 0;
        shell_sleep_request(ctx);
    } else if (act == ACT_CONFIRM && g_keys[g_sel] == PM_STOP) {
        void (*go)(app_ctx_t *) = g_go;
        sfx_play(SFX_CONFIRM);
        g_open = 0;
        settings_backup_stop();
        fprintf(stderr, "[PocketOS] backup stopped: %s\n", g_yes);
        go(ctx);
    } else if (act == ACT_CONFIRM) {
        int off = g_keys[g_sel] == PM_OFF, cc = g_cc_item;
        sfx_play(SFX_CONFIRM);
        g_open = 0;
        if (shell_ask_backup(ctx, off ? "Stop and power off" : "Stop and restart", off ? off_now : restart_now)) {
            g_cc_item = cc;   /* asked from the Control Center: keeping the backup goes back there */
            return;
        }
        fprintf(stderr, "[PocketOS] power dialog: %s\n", off ? "power off" : "restart");
        if (off) off_now(ctx); else restart_now(ctx);
    }
}

const char *pmenu_hint(void) {
    return g_card ? "[Left/Right] Choose  [A] OK  [B] Go on"
         : g_go ? "[Left/Right] Choose  [A] OK  [B] Keep backing up" : "[Left/Right] Choose  [A] OK  [B] Cancel";
}

void pmenu_render(app_ctx_t *ctx, SDL_Renderer *r) {
    static kb_sheet_t mo;   /* rises on open (MO_SHEET) */
    int dy = kb_sheet_dy(&mo, g_open);
    if (!g_open) return;
    static const kb_btn_t key[6] = {{"Cancel", KEY_ESC, 0}, {"Sleep", KEY_MOD, 0}, {"Restart", KEY_MOD, 0}, {"Power off", KEY_DNG, 0},
                                    {"Keep backing up", KEY_ESC, 0}, {"", KEY_DNG, 0}};
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = ctx->font;
    const ui_metrics_t *m = ui_m();
    /* the settings dialog metrics (settings_ui.h pn_*): one look for every confirmation */
    int con = m->console, tp = con ? m->heading_px : 26, bp = con ? ui_px(22) : 18, kp = con ? m->secondary_px : 20;
    int kh = con ? ui_px(68) : 56, w = con ? 820 : g_n == 4 ? 760 : 680, h = con ? 400 : 340;
    /* No hint bar under a fullscreen screen: chips in the panel (the lock screen has its own bar). */
    int foot = (ctx->fullscreen && !lock_active()) ? (con ? 72 : 56) : 0;
    int x = (SCREEN_W - w) / 2, y = (con ? 170 : 188) - foot / 2 + dy;
    if (foot && !ui_dots()) kb_veil(r, th, 0, KB_CONTENT_H, SCREEN_W, SCREEN_H - KB_CONTENT_H);   /* no bar here: dim to the edge */
    if (!ui_dots()) kb_panel(r, th, x, y, w, h + foot);
    int one = g_n == 2, off = one && g_keys[1] == PM_OFF;
    const char *title = g_card ? "This card can't be read" : g_go ? "A backup is still running" : !one ? "Power" : off ? "Power off?" : "Restart?";
    const char *body = g_card ? "Your files were not changed. Restart to try again. If it stays like this, check the card in a computer "
                                "and copy your files off it first."
                     : g_go ? "Stop it? The unfinished backup is removed. Your files, saves and older backups stay as they are."
                     : !one ? "Sleep stops the music and uses the least battery. Press power to wake. A game is paused, not saved."
                     : off ? "The handheld turns off. A game you are playing is paused, not saved."
                           : "The handheld starts again. A game you are playing is paused, not saved.";
    if (ui_dots()) {
        static const pm_key_t dk[6] = {{"Cancel", "back", 0}, {"Sleep", "moon", 0}, {"Restart", "repeat", 0}, {"Power off", "door", 1}, {"Keep backing up", "back", 0}, {"", "door", 1}};
        pm_key_t dkey[4];
        for (int i = 0; i < g_n; ++i) dkey[i] = dk[g_keys[i]];
        if (g_go) dkey[1].label = g_yes;
        if (g_card) dkey[2].label = "Go on without it";
        pmenu_dots(ctx, r, title, body, dkey, g_n, g_sel, foot > 0);
        return;
    }
    font_draw(f, r, title, x + 32, kb_ty(y + (con ? 54 : 50), tp), tp, FONT_SEMIBOLD, th->text);
    font_draw_wrapped(f, r, body, x + 32, y + (con ? 102 : 90), w - 64, bp, con ? bp * 4 / 3 + 2 : 26, FONT_MEDIUM, th->muted);
    kb_btn_t b[4];
    for (int i = 0; i < g_n; ++i) b[i] = key[g_keys[i]];
    if (g_go) b[1].label = g_yes;
    if (g_card) { b[0].style = KEY_PRI; b[2].label = "Go on without it"; }
    kb_buttons(r, f, th, x + 32, y + h - 32 - kh, kh, kp, con ? 24 : 16, b, g_n, g_sel);
    if (foot) shell_draw_hints(ctx, r, x + 32, y + h + 4, x + w - 32, pmenu_hint());
}
