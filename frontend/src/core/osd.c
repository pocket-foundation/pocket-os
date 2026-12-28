/* SPDX-License-Identifier: AGPL-3.0-only */
#include "core/osd.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/ui.h"
#include "core/sprite.h"
#include "core/types.h"

#include <stdio.h>

#define OSD_DURATION_MS       1600u
#define OSD_NOTE_MS           2600u   /* with a line to read */
#define TOAST_INFO_MS         2400u
#define TOAST_ERR_MS          3200u

static const char *vol_tag(int vol) { return vol > 120 ? "High" : (vol > 100 ? "Boost" : NULL); }

int osd_is_active(const osd_state_t *osd) {
    return osd && osd->kind != OSD_NONE && (Sint32)(osd->until_ms - SDL_GetTicks()) > 0;
}

void osd_show_volume(osd_state_t *osd, int vol, int max_vol, const char *note) {
    osd->kind = OSD_VOLUME;
    osd->value = vol;
    osd->max_val = max_vol > 0 ? max_vol : 100;
    osd->note = note;
    osd->until_ms = SDL_GetTicks() + (note ? OSD_NOTE_MS : OSD_DURATION_MS);
}

void osd_show_brightness(osd_state_t *osd, int pct) {
    osd->kind = OSD_BRIGHTNESS;
    osd->value = pct;
    osd->max_val = 100;
    osd->note = NULL;
    osd->until_ms = SDL_GetTicks() + OSD_DURATION_MS;
}

void osd_draw_vol_icon(SDL_Renderer *r, int cx, int cy, int vol, SDL_Color col) {
    sprite_icon(r, vol <= 0 ? ICON_MUTE : ICON_VOL, 24, cx, cy, col);
}

void osd_draw_bright_icon(SDL_Renderer *r, int cx, int cy, int pct, SDL_Color col) {
    sprite_icon(r, pct < 50 ? ICON_MOON : ICON_SUN, 24, cx, cy, col);
}

/* 10 px track + ink fill with an optional 100 % notch (volume boost range). */
static void level_bar(SDL_Renderer *r, const theme_t *th, int x, int y, int w,
                      int val, int max_val, int notch, SDL_Color fill) {
    if (max_val <= 0) max_val = 100;
    draw_rrect(r, x, y, w, 10, 5, th->track);
    int fw = val <= 0 ? 0 : (val * w) / max_val;
    if (fw > w) fw = w;
    if (fw > 0) draw_rrect(r, x, y, fw < 10 ? 10 : fw, 10, 5, fill);
    if (notch > 0 && notch < max_val) draw_rrect(r, x + (notch * w) / max_val - 1, y - 4, 3, 18, 1, th->control);
}

void osd_render(const osd_state_t *osd, SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int toast_up) {
    if (!osd || osd->kind == OSD_NONE) return;
    if ((Sint32)(osd->until_ms - SDL_GetTicks()) <= 0) return;
    int is_vol = (osd->kind == OSD_VOLUME), val = osd->value;
    int max_val = osd->max_val > 0 ? osd->max_val : 100;
    const char *tag = is_vol ? vol_tag(val) : (val <= 10 ? "Min" : (val >= 100 ? "Max" : NULL));
    SDL_Color ink = (is_vol && val > 100) ? th->danger_ink : th->text;

    if (ui_console()) {   /* icon, 18 px bar, value at 24 px; under the band (on it while a toast shows) */
        const char *note = is_vol ? osd->note : NULL;
        const int w = 560, h = note ? 86 : 64, x = (SCREEN_W - w) / 2, y = toast_up ? (note ? 4 : 6) : ui_m()->topbar_h + 8;
        const int cy = y + (note ? 28 : h / 2);
        kb_panel_box(r, th, x, y, w, h);
        sprite_icon(r, is_vol ? (val <= 0 || note ? ICON_MUTE : ICON_VOL) : val < 50 ? ICON_MOON : ICON_SUN, 32, x + 42, cy, val == 0 && is_vol ? th->muted : ink);
        int bx = x + 76, bw = w - 76 - 130;
        kb_bar(r, bx, cy - 9, bw, 18, (double)val / max_val, th->track, is_vol ? (val > 100 ? th->danger : th->text) : th->text);
        if (is_vol && max_val > 100) draw_rrect(r, bx + 100 * bw / max_val - 2, cy - 15, 4, 30, 2, th->control);
        char vb[16];
        if (is_vol && val == 0) snprintf(vb, sizeof(vb), "Muted");
        else snprintf(vb, sizeof(vb), "%d%%", val);
        font_draw_tnum_right(f, r, vb, x + w - 26, kb_ty(cy, 24), 24, FONT_SEMIBOLD, (is_vol && val == 0) ? th->muted : ink);
        if (note) font_draw_ellipsis(f, r, note, bx, kb_ty(y + 64, 20), w - 76 - 26, 20, FONT_MEDIUM, th->text);
        return;
    }
    const int x = 292, y = TOPBAR_H + 8, w = 440, h = 60;   /* under the band; the toast sits on it */
    kb_panel_box(r, th, x, y, w, h);
    if (is_vol) osd_draw_vol_icon(r, x + 34, y + h / 2, val, val == 0 ? th->muted : ink);
    else        osd_draw_bright_icon(r, x + 34, y + h / 2, val, th->text);
    level_bar(r, th, x + 64, y + 25, 236, val, max_val, is_vol ? 100 : 0, ink);
    if (tag) font_draw(f, r, tag, x + 312, kb_ty(y + h / 2, 16), 16, FONT_MEDIUM, is_vol ? ink : th->muted);
    char buf[16];
    if (is_vol && val == 0) snprintf(buf, sizeof(buf), "Muted");
    else snprintf(buf, sizeof(buf), "%d%%", val);
    font_draw_tnum_right(f, r, buf, x + w - 22, kb_ty(y + h / 2, 20), 20, FONT_SEMIBOLD,
                         (is_vol && val == 0) ? th->muted : ink);
}

void toast_show(toast_state_t *t, const char *msg, int is_error) {
    if (!t || !msg) return;
    Uint32 now = SDL_GetTicks();
    int showing = t->msg[0] && (Sint32)(t->until_ms - now) > (Sint32)MO_TOAST;
    t->start_ms = showing ? now - MO_TOAST : now;   /* a replacement does not blink */
    snprintf(t->msg, sizeof(t->msg), "%.127s", msg);
    t->is_error = is_error ? 1 : 0;
    t->until_ms = SDL_GetTicks() + (t->is_error ? TOAST_ERR_MS : TOAST_INFO_MS);
}

int toast_is_active(const toast_state_t *t) { return t && t->msg[0] && (Sint32)(t->until_ms - SDL_GetTicks()) > 0; }

void toast_render(const toast_state_t *t, SDL_Renderer *r, font_ctx_t *f,
                  const theme_t *th, int osd_active) {
    if (!toast_is_active(t)) return;
    /* fade + 12 px drop in, fade out at the end; motion off = no tween */
    Uint32 now = SDL_GetTicks(), age = now - t->start_ms, left = t->until_ms - now;
    float k = 1.0f;
    if (motion_level() < 2) {
        float a = age < MO_TOAST ? (float)age / MO_TOAST : 1.0f, b = left < MO_TOAST ? (float)left / MO_TOAST : 1.0f;
        k = motion_ease(a < b ? a : b);
    }
    Uint8 al = (Uint8)(255 * k);
    int dy = -(int)((1.0f - k) * motion_dx(12));
    theme_t ft = *th;   /* every colour this toast uses, faded */
    SDL_Color *fade[] = {&ft.bg, &ft.control, &ft.text, &ft.danger, &ft.danger_ink, &ft.danger_fg, &ft.accent,
                         &ft.esc, &ft.esc_fg};
    for (unsigned i = 0; i < sizeof(fade) / sizeof(fade[0]); ++i) fade[i]->a = (Uint8)(fade[i]->a * al / 255);
    th = &ft;
    if (ui_console()) {   /* one line under the top band: status tile + 24 px text */
        int h = ui_px(68), px = ui_px(24), tw = font_measure(f, t->msg, px, FONT_SEMIBOLD);
        int w = tw + 24 + 40 + 12 + 24 + 4;
        if (w > 900) w = 900;
        int x = (SCREEN_W - w) / 2, y = ui_m()->topbar_h + 16 + dy, cy = y + h / 2;
        if (motion_level() == 0 && age < MO_POP) {   /* v5 toast pop: drops 12 px, 92 -> 100 % on a spring */
            float e = motion_ease_back((float)age / MO_POP, 1.7f);
            int ix = (int)(w * 0.08f * (1.0f - e) / 2), iy = (int)(h * 0.08f * (1.0f - e) / 2);
            y = ui_m()->topbar_h + 16 - (int)(12.0f * (1.0f - e)), cy = y + h / 2;
            kb_panel_box(r, th, x + ix, y + iy, w - 2 * ix, h - 2 * iy);
            motion_poke();
        } else kb_panel_box(r, th, x, y, w, h);
        draw_rrect(r, x + 24, cy - 20, 40, 40, 12, t->is_error ? th->danger : th->esc);
        if (t->is_error) {
            draw_rrect(r, x + 24 + 17, cy - 12, 6, 15, 3, th->danger_fg);
            draw_disc(r, x + 24 + 20, cy + 9, 6, th->danger_fg);
        } else kb_check(r, x + 24 + 20, cy, 24, th->esc_fg);
        font_draw_ellipsis(f, r, t->msg, x + 24 + 40 + 12, kb_ty(cy, px), w - 24 - 40 - 12 - 24, px, FONT_SEMIBOLD,
                           t->is_error ? th->danger_ink : th->text);
        return;
    }
    int tw = font_measure(f, t->msg, 20, FONT_MEDIUM);
    int w = tw + 78;
    if (w < 220) w = 220;
    if (w > 680) w = 680;
    (void)osd_active;   /* the OSD sits under the band, the toast on it */
    int x = (SCREEN_W - w) / 2, y = 14 + dy, h = 56;
    kb_panel_box(r, th, x, y, w, h);   /* border budget: toasts are overlay panels */
    kb_marker(r, x + 24, y + h / 2 - 7, 14, t->is_error ? th->danger : th->accent);
    font_draw_ellipsis(f, r, t->msg, x + 52, kb_ty(y + h / 2, 20), w - 76, 20, FONT_MEDIUM,
                       t->is_error ? th->danger_ink : th->text);
}
