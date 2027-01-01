/* SPDX-License-Identifier: AGPL-3.0-only */
/* Lock screen drawing (state: lock_screen.c; dots and the settings pad:
 * lock_pad.c; music card: lock_music.c). docs/ux/03-system-flows-and-states.md §3.
 *
 * Calm and dark (no glare when waking in a dark room: Frost falls back to
 * Onyx; Onyx and Smoke keep their own). One status line (wi-fi, battery,
 * notifications, sleep timer), a big medium-weight clock and the date; with a
 * song loaded the clock steps up and the now-playing card sits under it; one
 * centred hint at the foot. B unlocks (A plays / pauses music); with a passcode the entry replaces it.
 * A wallpaper (lock_wall.c, core/wallpaper.h) replaces the plain fill; it is
 * dark by construction, so the text keeps the dark palette.
 *
 * Low power: lock_frame_same() fingerprints everything on show. While it
 * does not change and nothing overlays the lock, shell.c skips the frame (no
 * draw, no blit): the panel is only rewritten when the minute, the battery,
 * the song or its whole-second position changes, or on input. */
#include "shell/shell_dots.h"
#include "core/clock.h"
#include "core/draw.h"
#include "core/kb.h"
#include "core/prefs.h"
#include "core/sprite.h"
#include "core/sys_hw.h"
#include "core/wallpaper.h"
#include "core/ui.h"
#include "core/kb_form.h"
#include "domains/media/media_session.h"
#include "domains/settings/settings_net.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

int lock_theme_idx(const app_ctx_t *ctx) {
    const theme_t *th = app_theme(ctx);
    return (th->bg.r + th->bg.g + th->bg.b) / 3 < 128 ? ctx->theme_idx : 1;
}

static void date_text(char *date, size_t cap) {
    snprintf(date, cap, "Date not set");
    if (!clock_valid()) return;
    struct tm tmv;
    char raw[48];
    clock_local(&tmv);
    strftime(raw, sizeof(raw), "%A %e %B", &tmv);
    kb_copy(date, cap, raw);
    for (char *p = strstr(date, "  "); p; p = strstr(date, "  ")) memmove(p, p + 1, strlen(p));
}

/* Status line, centred: lock glyph, wi-fi (as in the top bar), battery, notifications, sleep timer. */
static void status_line(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th) {
    font_ctx_t *f = ctx->font;
    int con = ui_console(), cy = con ? 44 : 40, px = ui_meta_px(), ic = con ? 24 : 20;
    char txt[96] = "", t[24];
    int batt = -1, chg = 0, n = notify_count(), off = 0;
    sys_hw_get_battery(&batt, &chg);
    if (batt >= 0) off += snprintf(txt + off, sizeof(txt) - (size_t)off, "%d%%", batt);
    if (n > 0 && off < (int)sizeof(txt))
        off += snprintf(txt + off, sizeof(txt) - (size_t)off, "%s%d notification%s", off ? "  \xC2\xB7  " : "", n,
                        n == 1 ? "" : "s");
    if (sleep_timer_left_s() >= 0 && off < (int)sizeof(txt)) {
        sleep_timer_label(t, sizeof(t));
        snprintf(txt + off, sizeof(txt) - (size_t)off, "%ssleep %s", off ? "  \xC2\xB7  " : "", t);
    }
    int wifi = settings_net_bar_level();   /* -1 no radio, KB_WIFI_OFF, 0 unlit, 1..4 */
    int ww = wifi != -1 ? KB_WIFI_SW + 14 : 0;
    int bw = batt >= 0 ? KB_BATTERY_W + 10 : 0, tw = font_measure(f, txt, px, FONT_MEDIUM);
    int x = (SCREEN_W - (ic + 16 + ww + bw + tw)) / 2;
    sprite_icon(r, ICON_LOCK, ic, x + ic / 2, cy, th->muted);
    x += ic + 16;
    if (wifi != -1) { kb_wifi(r, th, x, cy - KB_WIFI_SH / 2, wifi, 1); x += ww; }
    if (batt >= 0) { kb_battery(r, th, x, cy - KB_BATTERY_H / 2, batt, chg, th->bg); x += bw; }
    font_draw(f, r, txt, x, kb_ty(cy, px), px, FONT_MEDIUM, th->muted);
}

/* Clock (medium weight, tabular) centred on cy, date under it; returns the date's centre. */
static int clock_block(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th, int cy, int px) {
    font_ctx_t *f = ctx->font;
    char hm[16], date[48];
    clock_hm(hm, sizeof(hm), prefs_get()->time_24h);
    date_text(date, sizeof(date));
    int cs = font_disp(f, FD_CLOCK, FONT_MEDIUM), cw = font_measure_tnum(f, hm, px, cs);
    font_draw_tnum(f, r, hm, (SCREEN_W - cw) / 2, kb_ty(cy, px), px, cs, th->text);
    int dp = ui_console() ? ui_m()->primary_px : 24, dy = cy + px * 36 / 100 + 30 + px / 6;
    font_draw_center(f, r, date, SCREEN_W / 2, kb_ty(dy, dp), dp, FONT_MEDIUM, th->muted);
    return dy;
}

static void flash_line(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th, int cy) {
    const char *msg = lock_flash();
    int px = ui_value_px();
    if (msg) font_draw_center(ctx->font, r, msg, SCREEN_W / 2, kb_ty(cy, px), px, FONT_MEDIUM, th->text);
}

void lock_render(app_ctx_t *ctx, SDL_Renderer *r) {
    int saved = ctx->theme_idx;
    ctx->theme_idx = lock_theme_idx(ctx);   /* shell_draw_hints reads the ctx theme */
    const theme_t *th = app_theme(ctx);
    int con = ui_console(), hint_y = con ? 688 : 696;
    theme_t wt = *th;   /* on a wallpaper the secondary text takes the full ink */
    const theme_t *card = th;
    int wall = lock_wall_draw(r);
    if (wall) { wt.muted = wt.text; th = &wt; if (ui_dots()) lock_dots_ink(&wt); }
    else draw_rect(r, 0, 0, SCREEN_W, SCREEN_H, th->bg);
    if (!ui_dots()) status_line(ctx, r, th);

    if (ui_dots()) lock_dots_render(ctx, r, th, card, wall);
    else if (lock_mode_code()) {
        theme_t dt = *th;   /* empty passcode dots must show on a picture */
        if (th == &wt) dt.surface_2 = card->muted;
        lock_code_entry(ctx, r, &dt);
        static const char *const k[2] = {"D-Pad", "B"}, *const l[2] = {"Enter", "Back"};
        if (!pmenu_open()) lock_center_hints(ctx, r, th, hint_y, k, l, 2);
    } else {
        if (lock_music_on()) {
            int dy = clock_block(ctx, r, th, con ? 168 : 172, con ? 132 : 120);
            lock_music_draw(ctx, r, card, dy + (con ? 44 : 42));
        } else {
            clock_block(ctx, r, th, con ? 292 : 300, con ? 208 : 184);
        }
        flash_line(ctx, r, th, con ? 632 : 640);
        static const char *const k[1] = {"B"}, *const l[1] = {"Unlock"};
        if (!pmenu_open()) lock_center_hints(ctx, r, th, hint_y, k, l, 1);
    }
    if (pmenu_open()) {   /* the bar every screen has under a dialog: its veil stops there, the picture would stay bright */
        draw_rect(r, 0, KB_CONTENT_H, SCREEN_W, SCREEN_H - KB_CONTENT_H, card->bg);
        shell_draw_hints(ctx, r, ui_dots() ? 16 : 32, HINTS_Y, SCREEN_W - 32, lock_hint());
    }
    ctx->theme_idx = saved;
}

/* The wallpaper editor's preview: the same status line, clock and date. */
void lock_preview_draw(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th) {
    theme_t wt = *th;
    wt.muted = wt.text;
    if (ui_dots()) { lock_dots_ink(&wt); lock_dots_preview(ctx, r, &wt); return; }
    status_line(ctx, r, &wt);
    clock_block(ctx, r, &wt, ui_console() ? 292 : 300, ui_console() ? 208 : 184);
}

/* ---- frame skipping ---- */

static uint64_t fnv(uint64_t h, const void *p, size_t n) {
    const unsigned char *s = p;
    for (size_t i = 0; i < n; ++i) h = (h ^ s[i]) * 1099511628211ull;
    return h;
}

static uint64_t g_last_sig;
void lock_frame_reset(void) { g_last_sig = 0; }   /* lock engaged: the first frame is always drawn */

int lock_frame_same(app_ctx_t *ctx, SDL_Renderer *r, int busy) {
    char hm[16];
    clock_hm(hm, sizeof(hm), prefs_get()->time_24h);
    int v[21] = {busy, ctx->theme_idx, ui_console() | (int)(wall_gen() << 1), lock_mode_code(), lock_entered(), lock_shake_dx(),
                 lock_wrong(), lock_flash() != NULL, lock_cooldown_s(), notify_count(), sleep_timer_left_s() / 60,
                 lock_music_on(), 0, 0, 0, 0, 0, -1, 0, pmenu_open(), settings_net_bar_level()};
    sys_hw_get_battery(&v[12], &v[13]);
    const music_status_t *ms = media_session_status();
    if (v[11]) { v[14] = ms->playing; v[16] = ms->pos_sec; v[17] = ms->dur_sec; v[18] = ms->index; }
    uint64_t h = fnv(1469598103934665603ull, v, sizeof(v));
    h = fnv(h, hm, strlen(hm));
    if (v[11]) {
        h = fnv(h, ms->title, strlen(ms->title));
        SDL_Texture *art = media_art_now(r, MEDIA_ART_BIG);   /* cover arrived: draw once more */
        h = fnv(h, &art, sizeof(art));
    }
    int same = !busy && g_last_sig && h == g_last_sig;
    g_last_sig = h;
    return same;
}
