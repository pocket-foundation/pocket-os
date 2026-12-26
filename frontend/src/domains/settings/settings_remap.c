/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings -> buttons -> button mapping (REQ §5.6 global remap).
 *
 * Applied in pocket-inputd's virtual pad (buttons.conf, SIGHUP), not in the UI
 * input layer: the UI, the in-process cores and PortMaster ports all read that
 * one pad, so a remap means the same thing everywhere and nothing else needs a
 * second table. MENU, the D-pad, volume, F1 / F2, home and FN stay fixed
 * (reserved OS keys). Per-game mapping in the game pause menu is a later step.
 *
 * Edits are staged; "apply" saves and starts a 10 s "keep this layout?"
 * countdown that has to be answered with the new A. No answer, or B, puts the
 * old layout back, so a mapping that loses A or B cannot lock anyone out. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_ctrl.h"
#include "domains/settings/ctrl_conf.h"
#include "core/dev_mode.h"
#include "core/kb.h"

#include <stdio.h>
#include <string.h>

#define R_SWAP  0
#define R_FIRST 1                        /* first mapping row */
#define R_RESET (R_FIRST + CTRL_REMAP_N)
#define R_APPLY (R_RESET + 1)
#define R_COUNT (R_APPLY + 1)
#define KEEP_MS 10000u

static ctrl_remap_t g_m, g_saved, g_prev;
static int    g_sel, g_top;
static Uint32 g_count_at;   /* countdown start, 0 = none */
static const char *g_err;

void remap_open(void) {
    ctrl_remap_load(&g_saved);
    g_m = g_saved;
    g_sel = g_top = 0;
    g_err = NULL;
}

static int swapped(const ctrl_remap_t *m) { return m->fn[CP_A] == CP_B && m->fn[CP_B] == CP_A; }
int remap_counting(void) { return g_count_at != 0; }

static void put(app_ctx_t *ctx, const ctrl_remap_t *m) {
    if (ctrl_remap_save(m) == 0) ctrl_notify_inputd();
    else if (ctx && !dev_snapshot_active()) shell_toast(ctx, "Couldn't save the button mapping", 1);
}

static void revert(app_ctx_t *ctx) {
    g_count_at = 0;
    put(ctx, &g_prev);
    g_saved = g_m = g_prev;
    if (ctx) shell_toast(ctx, "Previous layout restored", 0);
}

void remap_tick(app_ctx_t *ctx) {
    if (g_count_at && SDL_GetTicks() - g_count_at >= KEEP_MS) revert(ctx);
}

static void apply(app_ctx_t *ctx) {
    if (!ctrl_remap_valid(&g_m)) { g_err = "Some button has to be A and some button B."; return; }
    if (memcmp(&g_m, &g_saved, sizeof(g_m)) == 0) { shell_toast(ctx, "Nothing changed", 0); return; }
    g_prev = g_saved;
    put(ctx, &g_m);
    g_saved = g_m;
    g_count_at = SDL_GetTicks();
    if (!g_count_at) g_count_at = 1;
}

int remap_on_action(app_ctx_t *ctx, input_action_t act) {
    if (g_count_at) {   /* the countdown owns input: a keeps, b goes back */
        if (act == ACT_CONFIRM) { g_count_at = 0; shell_toast(ctx, "New layout kept", 0); }
        else if (act == ACT_BACK || act == ACT_QUICK) revert(ctx);
        return 1;
    }
    if (act == ACT_BACK || act == ACT_QUICK) {
        if (memcmp(&g_m, &g_saved, sizeof(g_m)) != 0) shell_toast(ctx, "Changes not applied", 0);
        return 0;
    }
    g_err = NULL;
    if (act == ACT_UP && g_sel > 0) --g_sel;
    else if (act == ACT_DOWN && g_sel < R_COUNT - 1) ++g_sel;
    else if (g_sel >= R_FIRST && g_sel < R_RESET && (act == ACT_LEFT || act == ACT_RIGHT)) {
        int *fn = &g_m.fn[g_sel - R_FIRST];
        *fn = (*fn + (act == ACT_RIGHT ? 1 : -1) + CTRL_REMAP_N) % CTRL_REMAP_N;
    } else if (act == ACT_CONFIRM || ((act == ACT_LEFT || act == ACT_RIGHT) && g_sel == R_SWAP)) {
        if (g_sel == R_SWAP) {
            int on = swapped(&g_m);
            g_m.fn[CP_A] = on ? CP_A : CP_B;
            g_m.fn[CP_B] = on ? CP_B : CP_A;
        } else if (g_sel == R_RESET) {
            ctrl_remap_default(&g_m);
        } else if (g_sel == R_APPLY) {
            apply(ctx);
        }
    }
    if (g_sel < g_top) g_top = g_sel;
    if (g_sel >= g_top + PNL_ROWS) g_top = g_sel - PNL_ROWS + 1;
    return 1;
}

static void render_keep(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = ui_console(), tp = con ? pn_title_px() : 24, bp = con ? pn_body_px() : 20, kp = pn_key_px();
    int w = con ? 760 : 600, h = con ? 360 : 300, x = (SCREEN_W - w) / 2, y = con ? 170 : 190;
    kb_panel(r, th, x, y, w, h);
    font_draw(f, r, "Keep this layout?", x + 28, kb_ty(y + (con ? 52 : 46), tp), tp, FONT_SEMIBOLD, th->text);
    Uint32 left = KEEP_MS - (SDL_GetTicks() - g_count_at);
    char body[160];
    snprintf(body, sizeof(body), "Press the new A to keep it. If nothing is pressed, the old layout comes back in %u s.",
             (unsigned)((left + 999) / 1000));
    font_draw_wrapped(f, r, body, x + 28, y + (con ? 92 : 80), w - 56, bp, con ? pn_line(bp) : 28, FONT_MEDIUM, th->muted);
    int kw = con ? 240 : 200, kh = pn_key_h(), ky = y + h - kh - 32;
    SDL_Color fg = kb_key(r, th, x + w - 28 - kw, ky, kw, kh, KEY_PRI, 1);
    font_draw_center(f, r, "Keep", x + w - 28 - kw / 2, kb_ty(ky + kh / 2, kp), kp, FONT_SEMIBOLD, fg);
    fg = kb_key(r, th, x + w - 28 - kw * 2 - 24, ky, kw, kh, KEY_ESC, 0);
    font_draw_center(f, r, "Go back", x + w - 28 - kw * 3 / 2 - 24, kb_ty(ky + kh / 2, kp), kp, FONT_SEMIBOLD, fg);
}

void remap_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (g_count_at) kb_focus_suppress(1);
    ctrl_panel(ctx, r, "Button mapping", "Physical button \xE2\x86\x92 what it does");
    int dirty = memcmp(&g_m, &g_saved, sizeof(g_m)) != 0;
    for (int slot = 0; slot < PNL_ROWS && g_top + slot < R_COUNT; ++slot) {
        int i = g_top + slot;
        char label[40], sub[48], val[24];
        ctrl_row_t row = {label, sub, val, 0, 0, 0};
        sub[0] = val[0] = '\0';
        if (i == R_SWAP) {
            snprintf(label, sizeof(label), "Swap A and B");
            snprintf(sub, sizeof(sub), "Xbox layout: confirm on the bottom button");
            row.kind = 1;
            row.toggle_on = swapped(&g_m);
            row.value = NULL;
        } else if (i == R_RESET) {
            snprintf(label, sizeof(label), "Reset to default");
            snprintf(sub, sizeof(sub), "Every button does what it says");
            row.kind = 2;
            row.value = NULL;
        } else if (i == R_APPLY) {
            snprintf(label, sizeof(label), "Apply");
            snprintf(sub, sizeof(sub), "%s", dirty ? "You confirm with the new A" : "No changes yet");
            row.kind = 2;
            row.value = NULL;
        } else {
            int p = i - R_FIRST, fn = g_m.fn[p];
            snprintf(label, sizeof(label), "%s button", ctrl_pin_show(p));
            if (fn != p) snprintf(sub, sizeof(sub), "Changed \xC2\xB7 factory %s", ctrl_pin_show(p));
            snprintf(val, sizeof(val), "%s", ctrl_pin_show(fn));
        }
        ctrl_row(ctx, r, slot, &row, i == g_sel);
    }
    if (g_err) ctrl_footer(ctx, r, g_err, 1);
    else ctrl_footer(ctx, r, "Menu, the d-pad, volume, F1, F2 and home always keep their job.", 0);
    if (g_count_at) { kb_focus_suppress(0); render_keep(ctx, r); }
}

const char *remap_hint(void) {
    if (g_count_at) return "[A] Keep  [B] Go back";
    if (g_sel >= R_FIRST && g_sel < R_RESET) return "[Up/Down] Choose  [Left/Right] Change  [B] Back";
    if (g_sel == R_SWAP) return "[Up/Down] Choose  [A] Switch  [B] Back";
    return g_sel == R_APPLY ? "[Up/Down] Choose  [A] Apply  [B] Back" : "[Up/Down] Choose  [A] Reset  [B] Back";
}
