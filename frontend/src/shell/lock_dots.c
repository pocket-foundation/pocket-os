/* SPDX-License-Identifier: AGPL-3.0-only */
/* The lock screen in the new look: the time in large dots, what plays with its three keys, and the code as four squares. */
#include "shell/shell_dots.h"
#include "core/clock.h"
#include "core/kb.h"
#include "core/moves.h"
#include "core/kb_form.h"
#include "core/lock.h"
#include "core/prefs.h"
#include "core/sys_hw.h"
#include "core/ui.h"
#include "domains/media/media_session.h"
#include "domains/settings/settings_net.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

/* ---- the time ---- */

/* "4:25" and, with a 12-hour clock, " pm" in small dots behind it. */
static const char *now(char *hm, size_t cap) {
    clock_hm(hm, cap, prefs_get()->time_24h);
    char *sp = strchr(hm, ' ');
    if (!sp) return "";
    *sp = '\0';
    return sp + 1;
}

#define SMALL(p) ((p) > 12 ? (p) * 0.34f : (p) * 0.5f)

int dots_clock_w(float p) {
    char hm[16];
    const char *half = now(hm, sizeof(hm));
    return dots_text_w(hm, p) + (half[0] ? (int)(p * 1.6f) + dots_text_w(half, SMALL(p)) : 0);
}

int dots_clock(SDL_Renderer *r, int id, int x, int y, float p, SDL_Color c) {
    char hm[16], upto[16];
    const char *half = now(hm, sizeof(hm)), *colon = strchr(hm, ':');
    int w = dots_text_w(hm, p);
    if (half[0]) dots_text(r, half, x + w + (int)(p * 1.6f), y + (int)(9 * (p - SMALL(p)) - (p > 12 ? 2 * SMALL(p) : 0)), SMALL(p), c, DOTS_LEFT);
    if (!colon) { dots_text(r, hm, x, y, p, c, DOTS_LEFT); return w; }
    snprintf(upto, sizeof(upto), "%.*s", (int)(colon - hm), hm);
    mv_digits(r, id, upto, x, y, p, c, DOTS_LEFT);
    snprintf(upto, sizeof(upto), "%.*s", (int)(colon - hm) + 1, hm);
    dots_text(r, ":", x + dots_text_w(upto, p) - dots_text_w(":", p), y, p, DOTS_LIVE, DOTS_LEFT);
    mv_digits(r, id + 1, colon + 1, x + w - dots_text_w(colon + 1, p), y, p, c, DOTS_LEFT);
    return dots_clock_w(p);
}

void dots_date(char *out, size_t cap) {
    struct tm t;
    char raw[48];
    snprintf(out, cap, "Date not set");
    if (!clock_valid()) return;
    clock_local(&t);
    strftime(raw, sizeof(raw), "%A %e %B", &t);
    kb_copy(out, cap, raw);
    for (char *p = strstr(out, "  "); p; p = strstr(out, "  ")) memmove(p, p + 1, strlen(p));
}

/* Date left, Wi-Fi and battery right, both as wide as the time above; a second line only when there is something to say. */
static void clock_block(const dk_t *k, SDL_Color off, int y) {
    const theme_t *th = k->th;
    char s[64], t[24];
    float p = 26;
    while (p > 10 && dots_clock_w(p) > 900) p -= 1;
    int w = dots_clock_w(p), x = (SCREEN_W - w) / 2, cy = y + (int)(p * 9) + 46, px = ui_px(27), batt = -1, chg = 0, rx, lx;
    dots_clock(k->r, MV_D_LOCK_H, x, y, p, th->text);
    if (w < 620) w = 620;
    lx = (SCREEN_W - w) / 2;
    rx = lx + w;
    sys_hw_get_battery(&batt, &chg);
    if (batt >= 0) {
        int bp = ui_px(20), lit = (batt + 5) / 10;
        snprintf(s, sizeof(s), "%d%%", batt);
        rx -= font_draw_right(k->f, k->r, s, rx, kb_ty(cy, bp), bp, FONT_MONO, th->muted) + 14 + 160;
        dots_field(k->r, rx, cy - 8, 10, 1, lit < 1 ? 1 : lit, 16, 0.8f, batt <= KB_BATTERY_LOW && !chg ? th->danger : th->text, off);
    }
    if (settings_net_bar_level() > 0) { rx -= 20; dots_pic(k->r, "wifi", rx, cy, 2.2f, th->text, DOTS_RIGHT); rx -= 40; }
    dots_date(s, sizeof(s));
    while (px > 20 && font_measure(k->f, s, px, FONT_SEMIBOLD) > rx - 16 - lx) --px;
    font_draw_ellipsis(k->f, k->r, s, lx, kb_ty(cy, px), rx - 16 - lx, px, FONT_SEMIBOLD, th->text);
    int n = notify_count(), o = 0;
    s[0] = '\0';
    if (chg) o = snprintf(s, sizeof(s), "Charging");
    if (n > 0) o += snprintf(s + o, sizeof(s) - (size_t)o, "%s%d notification%s", o ? ", " : "", n, n == 1 ? "" : "s");
    if (sleep_timer_left_s() >= 0) { sleep_timer_label(t, sizeof(t)); snprintf(s + o, sizeof(s) - (size_t)o, "%s%s %s", o ? ", " : "", o ? "sleep timer" : "Sleep timer", t); }
    const char *msg = lock_mode_code() ? NULL : lock_flash();   /* an answer to a press takes the line */
    font_draw_ellipsis(k->f, k->r, msg ? msg : s, lx, kb_ty(cy + px + 10, ui_px(20)), w, ui_px(20), msg ? FONT_SEMIBOLD : FONT_MEDIUM, msg ? th->text : th->muted);
}

void lock_dots_ink(theme_t *t) {
    if (!ui_light()) return;
    t->text = t->muted = t->inv_fg;
    t->surface = t->surface_2 = t->inv_fill;
    t->danger_ink = (SDL_Color){0xFF, 0x7A, 0x72, 255};
}

/* ---- what plays ---- */

static void music_key(const dk_t *k, SDL_Rect q, const char *pic, const char *chip, const char *label) {
    const theme_t *th = k->th;
    int px = ui_px(20), cw = kb_keychip(NULL, k->f, th, 0, 0, chip), cy = q.y + 84, tw;
    draw_rrect(k->r, q.x, q.y, q.w, q.h, DK_R, th->surface);
    dots_pic(k->r, pic, q.x + q.w / 2, q.y + 38, 3.6f, th->text, DOTS_CENTER);
    while ((tw = font_measure(k->f, label, px, FONT_SEMIBOLD)) + cw + 10 > q.w - 16 && px > 16) --px;
    int x = q.x + (q.w - cw - 10 - tw) / 2;
    kb_keychip(k->r, k->f, th, x, cy - ui_m()->keycap_h / 2, chip);
    font_draw(k->f, k->r, label, x + cw + 10, kb_ty(cy, px), px, FONT_SEMIBOLD, th->text);
}

static void music(const dk_t *k) {
    const theme_t *th = k->th;
    const music_status_t *ms = media_session_status();
    const int y = 428;
    char away[96];
    dk_tile(k, (SDL_Rect){118, y, 788, 132});
    SDL_Texture *art = lock_music_cover(k->r, 108);
    if (art) {
        SDL_Rect d = {130, y + 12, 108, 108};
        SDL_RenderCopy(k->r, art, NULL, &d);
        dots_round(k->r, d, DK_PIC_R, th->surface);
    } else {
        draw_rrect(k->r, 130, y + 12, 108, 108, DK_PIC_R, th->surface_2);
        dots_pic(k->r, "note", 184, y + 66, 4, th->muted, DOTS_CENTER);
    }
    int tp = ui_px(25), sp = ui_px(19), tw = 560;
    if (ms->playing) dots_pic(k->r, "bars", 886, y + 36, 3, th->text, DOTS_RIGHT);
    font_draw_ellipsis(k->f, k->r, ms->title, 260, kb_ty(y + 36, tp), tw, tp, FONT_SEMIBOLD, th->text);
    font_draw_ellipsis(k->f, k->r, media_remote_on() ? media_remote_words(away, sizeof(away)) : ms->artist[0] ? ms->artist : "Unknown artist", 260,
                       kb_ty(y + 40 + tp, sp), tw, sp, FONT_MEDIUM, th->muted);
    dk_track(k, 256, y + 100, 43, 1, 14.6f, ms->dur_sec > 0 ? (double)ms->pos_sec / ms->dur_sec : 0, 0);
    music_key(k, (SDL_Rect){118, 572, 188, 112}, "prev", "L1", "Previous");
    music_key(k, (SDL_Rect){318, 572, 388, 112}, ms->playing ? "pause" : "play", "A", ms->playing ? "Pause" : "Play");
    music_key(k, (SDL_Rect){718, 572, 188, 112}, "next", "R1", "Next");
}

/* ---- the code ---- */

/* Four squares; a filled one is a press. Red while a wrong code shakes. */
static void squares(const dk_t *k, SDL_Color off, int cy) {
    int n = lock_cooldown_s() > 0 ? 0 : lock_entered(), x0 = SCREEN_W / 2 - LOCK_PIN_LEN * 32 + 6 + lock_shake_dx();
    for (int i = 0; i < LOCK_PIN_LEN; ++i)
        draw_rrect(k->r, x0 + i * 64, cy - 26, 52, 52, 16, i >= n ? off : lock_wrong() ? k->th->danger : k->th->text);
}

static void answer(const dk_t *k, const char *quiet, int cy) {
    char s[64];
    int px = ui_px(21), cool = lock_cooldown_s();
    const char *msg = cool > 0 ? NULL : lock_flash();
    if (cool > 0) snprintf(s, sizeof(s), "Too many tries. Again in %d s", cool);
    else snprintf(s, sizeof(s), "%s", msg ? msg : quiet);
    while (px > 16 && font_measure(k->f, s, px, FONT_MEDIUM) > 720) --px;
    font_draw_center(k->f, k->r, s, SCREEN_W / 2, kb_ty(cy, px), px, FONT_MEDIUM, msg ? k->th->danger_ink : k->th->muted);
}

void lock_dots_render(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th, const theme_t *card, int wall) {
    dk_t k = {r, ctx->font, th}, c = {r, ctx->font, card};
    SDL_Color off = wall ? card->control : card->track;
    const char *hint = lock_hint();
    if (lock_mode_code()) {
        clock_block(&k, off, 86);
        dots_text(r, "Code", SCREEN_W / 2, 448, 6, th->text, DOTS_CENTER);
        squares(&k, wall ? card->control : card->surface_2, 566);
        answer(&k, "Four presses of the D-pad", 632);
        hint = "[D-Pad] Enter  [B] Back";
    } else if (lock_music_on()) {
        clock_block(&k, off, 72);
        music(&c);
        hint = "[B] Unlock";
    } else {
        clock_block(&k, off, 210);
        hint = "[B] Unlock";
    }
    if (pmenu_open()) return;
    if (wall) {   /* words never sit on a bright shape */
        static const char *const kk[2] = {"D-Pad", "B"}, *const l[2] = {"Enter", "Back"}, *const b[1] = {"B"}, *const u[1] = {"Unlock"};
        lock_center_hints(ctx, r, th, SCREEN_H - 38, lock_mode_code() ? kk : b, lock_mode_code() ? l : u, lock_mode_code() ? 2 : 1);
    } else shell_draw_hints(ctx, r, 16, SCREEN_H - ui_m()->hintbar_h / 2 - 15, SCREEN_W - 32, hint);
}

void lock_dots_preview(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th) {
    dk_t k = {r, ctx->font, th};
    clock_block(&k, app_theme(ctx)->control, 210);
}

/* ---- setting the code, over Settings ---- */

void lock_dots_setup(app_ctx_t *ctx, SDL_Renderer *r) {
    dk_t k = {r, ctx->font, app_theme(ctx)};
    const theme_t *th = k.th;
    int step = lock_setup_step();
    static const char *const title[] = {"", "Your code now", "Code", "A new code", "Once more"};
    kb_veil(r, th, 0, 0, SCREEN_W, DK_BOT);
    draw_rrect(r, 130, 118, 764, 470, 26, th->surface);
    dots_text(r, title[step], SCREEN_W / 2, 164, 6, th->text, DOTS_CENTER);
    if (step == LOCK_SU_CHOOSE) {
        static const char *const lab[2] = {"Change it", "Turn it off"};
        dk_text(&k, "Change the code, or lock without one", 300, 262, 560, 22, 1, FONT_MEDIUM, th->muted);
        for (int i = 0; i < 2; ++i) {
            int x = 150 + i * 368, on = lock_choose_sel() == i, px = ui_px(23);
            draw_rrect(r, x, 330, 356, 96, 18, !on ? th->surface_2 : i ? th->danger : th->inv_fill);
            font_draw_center(k.f, r, lab[i], x + 178, kb_ty(378, px), px, FONT_SEMIBOLD, !on ? (i ? th->danger_ink : th->text) : i ? th->danger_fg : th->inv_fg);
        }
    } else {
        squares(&k, th->surface_2, 330);
        answer(&k, "Four presses of the D-pad", 412);
    }
    int px = ui_px(18);
    while (px > 16 && font_measure(k.f, "Forgot it? Delete the passcode line in .pocketos/settings.conf", px, FONT_MEDIUM) > 720) --px;
    font_draw_center(k.f, r, "Forgot it? Delete the passcode line in .pocketos/settings.conf", SCREEN_W / 2, kb_ty(536, px), px, FONT_MEDIUM, th->muted);
}
