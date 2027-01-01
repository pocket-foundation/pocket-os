/* SPDX-License-Identifier: AGPL-3.0-only */
/* First-boot "set date & time" prompt over Home (docs/date-time.md §prompt).
 *
 * Shown at most once per boot (/run/pocketos/clock-prompted, tmpfs) and only
 * while the clock is unset (year < 2025). It waits a short grace after start
 * (longer with a wi-fi link, so a boot-time NTP sync can win), and closes by
 * itself once the clock becomes valid. No timer of its own: it is checked on
 * every rendered frame, and the idle main loop still ticks once a second. It
 * is not a "busy" overlay, so a prompt that just sits there costs ~1 fps. */
#define _POSIX_C_SOURCE 200809L
#include "shell/shell_dots.h"
#include "core/ui.h"
#include "domains/settings/settings_screen.h"
#include "domains/settings/settings_net.h"
#include "core/clock.h"
#include "core/dev_mode.h"
#include "core/kb.h"
#include "core/sys_hw.h"

#include <stdio.h>
#include <unistd.h>

#define MARK "/run/pocketos/clock-prompted"
#define PX 192
#define PY 200
#define PW 640
#define PH 264

enum { P_WAIT = 0, P_OPEN, P_DONE };
enum { B_WIFI = 0, B_MANUAL, B_LATER, B_COUNT };

static int    g_state;
static int    g_sel;
static Uint32 g_t0;

static int real(void) { return sys_hw_is_handheld() && !dev_snapshot_active(); }
static int has_wifi(void) { return settings_net_available(); }

int clock_prompt_open(void) { return g_state == P_OPEN; }
void clock_prompt_skip(void) { if (g_state != P_OPEN) g_state = P_DONE; }

static void show(void) {
    g_state = P_OPEN;
    g_sel = has_wifi() ? B_WIFI : B_MANUAL;
    if (real()) {
        FILE *fp = fopen(MARK, "w");
        if (fp) fclose(fp);
    }
}

/* Once per rendered frame, before drawing the screen. */
void clock_prompt_frame(app_ctx_t *ctx) {
    if (g_state == P_DONE) return;
    if (clock_valid()) {   /* synced (or restored) before the user had to act */
        if (g_state == P_OPEN) shell_toast(ctx, "Clock set automatically", 0);
        g_state = P_DONE;
        return;
    }
    if (g_state == P_OPEN) return;
    Uint32 now = SDL_GetTicks();
    if (!g_t0) {
        g_t0 = now ? now : 1;
        if (real() && access(MARK, F_OK) == 0) { g_state = P_DONE; return; }   /* UI restart: already asked */
    }
    Uint32 grace = dev_snapshot_active() ? 0 : (sys_hw_wifi_state() == 1 ? 25000u : 6000u);
    if (now - g_t0 < grace) return;
    const screen_vtable_t *vt = ctx->screens[ctx->current];
    if (ctx->current != DOMAIN_HOME || ctx->quick_open || ctx->prerender || shell_power_pending() ||
        (vt && vt->modal_open && vt->modal_open(ctx)))
        return;   /* only over a quiet Home; try again next frame */
    show();
}

void shell_open_clock(app_ctx_t *ctx) {
    shell_push(ctx, DOMAIN_SETTINGS);
    settings_open_datetime(ctx, 1);
}

void clock_prompt_action(app_ctx_t *ctx, input_action_t act) {
    int lo = has_wifi() ? B_WIFI : B_MANUAL;
    if (act == ACT_LEFT && g_sel > lo) --g_sel;
    else if (act == ACT_RIGHT && g_sel < B_COUNT - 1) ++g_sel;
    else if (act == ACT_BACK || (act == ACT_CONFIRM && g_sel == B_LATER)) {
        g_state = P_DONE;
        shell_toast(ctx, "Set it any time in settings \xC2\xB7 date & time", 0);
    } else if (act == ACT_CONFIRM) {
        g_state = P_DONE;
        if (g_sel == B_WIFI) { shell_push(ctx, DOMAIN_SETTINGS); settings_open_wifi(ctx); }
        else shell_open_clock(ctx);
    }
}

const char *clock_prompt_hint(void) { return "[Left/Right] Choose  [A] OK  [B] Later"; }

void clock_prompt_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (g_state != P_OPEN) return;
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = ctx->font;
    static const char *const lbl[B_COUNT] = {"Connect to Wi-Fi", "Set manually", "Later"};
    static const kb_key_style_t st[B_COUNT] = {KEY_PRI, KEY_MOD, KEY_ESC};
    if (ui_dots()) { clock_prompt_dots(ctx, r, lbl, has_wifi() ? B_WIFI : B_MANUAL, B_COUNT, g_sel); return; }
    if (ui_console()) {   /* Roomy dialog: 32 / 24 px type, 84 px keys sized to their words */
        const ui_metrics_t *m = ui_m();
        const int pw = 860, ph = 390, px = (SCREEN_W - pw) / 2, py = (ui_content_bot() - ph) / 2 + 20;
        kb_panel(r, th, px, py, pw, ph);
        font_draw(f, r, "Set date & time", px + 36, kb_ty(py + 58, m->heading_px), m->heading_px, FONT_SEMIBOLD, th->text);
        font_draw_wrapped(f, r, has_wifi() ? "The clock isn't set yet. Connect to Wi-Fi and it sets itself, or set it by hand."
                                           : "The clock isn't set yet. Set the date and time by hand to keep recent activity in order.",
                          px + 36, py + 100, pw - 72, m->secondary_px, m->secondary_px + 10, FONT_MEDIUM, th->muted);
        int x = px + 36, ky = py + ph - 36 - m->key_h;
        for (int i = has_wifi() ? B_WIFI : B_MANUAL; i < B_COUNT; ++i) {
            int kw = font_measure(f, lbl[i], m->primary_px, FONT_SEMIBOLD) + 64;
            SDL_Color fg = kb_key(r, th, x, ky, kw, m->key_h, st[i], i == g_sel);
            font_draw_center(f, r, lbl[i], x + kw / 2, kb_ty(ky + m->key_h / 2, m->primary_px), m->primary_px,
                             FONT_SEMIBOLD, fg);
            x += kw + 22;
        }
        return;
    }
    kb_panel(r, th, PX, PY, PW, PH);
    font_draw(f, r, "Set date & time", PX + 32, kb_ty(PY + 50, 26), 26, FONT_SEMIBOLD, th->text);
    font_draw(f, r, has_wifi() ? "The clock isn't set yet. Connect to Wi-Fi and it sets"
                               : "The clock isn't set yet. Set the date and time",
              PX + 32, kb_ty(PY + 100, 18), 18, FONT_MEDIUM, th->muted);
    font_draw(f, r, has_wifi() ? "Itself, or set it by hand." : "By hand to keep recent activity in order.",
              PX + 32, kb_ty(PY + 128, 18), 18, FONT_MEDIUM, th->muted);

    static const int w[B_COUNT] = {224, 196, 132};
    int x = PX + 32, ky = PY + PH - 32 - 56;
    for (int i = has_wifi() ? B_WIFI : B_MANUAL; i < B_COUNT; ++i) {
        SDL_Color fg = kb_key(r, th, x, ky, w[i], 56, st[i], i == g_sel);
        font_draw_center(f, r, lbl[i], x + w[i] / 2, kb_ty(ky + 28, 20), 20, FONT_SEMIBOLD, fg);
        x += w[i] + 16;
    }
}
