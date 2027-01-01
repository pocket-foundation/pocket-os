/* SPDX-License-Identifier: AGPL-3.0-only */
/* Console UI theme variants: brand-coral accent; the focus plate stays ink (soft black in Frost) (see core/theme.h theme_console). */
#include "core/dots.h"
#include "core/theme.h"
#include "core/ui.h"

static theme_t g_con[THEME_COUNT];
static int     g_ready;

static SDL_Color rgb(unsigned v) { SDL_Color c = {(Uint8)(v >> 16), (Uint8)(v >> 8), (Uint8)v, 255}; return c; }

static int is_dark(const theme_t *t) {
    return (t->bg.r * 299 + t->bg.g * 587 + t->bg.b * 114) / 1000 < 90;
}

/* The new look: flat tiles, one ink, one fill for what is chosen; no colour but red for a loss. Dark is warm white on
 * true black with a cream choice, light is near black on pale grey with a near black choice. */
typedef struct { unsigned bg, tile, tile2, ink, muted, off, chosen, on_ink, on_muted, chosen_off, live, live_muted, live_off, edge, loss_ink; } dots_pal_t;
static const dots_pal_t DOTS_PAL[2] = {
    {0x000000, 0x18191B, 0x2C2E31, 0xF3ECDD, 0xA9A497, 0x3A3C3F, 0xF0E9DA, 0x17181A, 0x5A564C, 0xC9C2B2, 0x3F4246, 0xC9C3B5, 0x63676B, 0x5A5D62, 0xFF7A72},
    {0xCFD0CC, 0xF2F0E9, 0xDDDBD3, 0x161719, 0x57574F, 0xB2B3AC, 0x1B1C1E, 0xF3ECDD, 0xB3AEA1, 0x46484B, 0xB9BAB3, 0x3C3C36, 0x9D9E96, 0x85867F, 0xA01C24},
};

SDL_Color dots_tone(dots_tone_t t) {
    const dots_pal_t *p = &DOTS_PAL[ui_light()];
    return rgb(t == DOTS_TONE_ON ? p->live : t == DOTS_TONE_ON_MUTED ? p->live_muted : t == DOTS_TONE_ON_OFF ? p->live_off : p->chosen_off);
}

static const theme_t *dots(void) {
    static theme_t both[2];
    int light = ui_light();
    const dots_pal_t *p = &DOTS_PAL[light];
    theme_t *t = &both[light];
    if (t->name) return t;
    *t = THEMES[light ? 0 : 1];
    t->bg = t->band = rgb(p->bg);
    t->surface = t->display_bg = rgb(p->tile);
    t->surface_2 = t->focus_fill = t->focus = rgb(p->tile2);
    t->track = t->border = t->display_line = rgb(p->off);
    t->control = t->border_strong = rgb(p->edge);
    t->text = t->accent_ink = t->esc_ink = t->ok = t->display_ink = t->play = rgb(p->ink);
    t->muted = t->display_muted = rgb(p->muted);
    t->inv_fill = t->accent = rgb(p->chosen);
    t->inv_fg = t->accent_fg = rgb(p->on_ink);
    t->play_fg = t->esc_fg = rgb(light ? 0xF3ECDD : 0x17181A);
    t->inv_muted = rgb(p->on_muted);
    t->esc = rgb(p->live_muted);
    t->fam_blue = rgb(p->live);
    t->danger = rgb(0xB3202B); t->danger_fg = rgb(0xFFF1E6); t->danger_ink = rgb(p->loss_ink);
    t->display_yellow = rgb(0xFF5A1F);
    t->veil = light ? (SDL_Color){0x2A, 0x2B, 0x29, 120} : (SDL_Color){0, 0, 0, 165};
    return t;
}

const theme_t *theme_console(int idx) {
    if (ui_dots()) return dots();
    if (idx < 0 || idx >= THEME_COUNT) idx = 0;
    if (!g_ready) {
        for (int i = 0; i < THEME_COUNT; ++i) {
            theme_t *t = &g_con[i];
            *t = THEMES[i];
            t->fam_blue = THEMES[i].accent;            /* tiles keep their blue family */
            /* Frosted-glass Console UI palette over full-bleed wallpaper */
            t->bg         = (SDL_Color){18, 20, 30, 255};
            t->band       = (SDL_Color){18, 20, 30, 255};
            t->surface    = (SDL_Color){40, 42, 56, 178};
            t->surface_2  = (SDL_Color){58, 62, 80, 198};
            t->control    = (SDL_Color){255, 255, 255, 52};
            t->text       = (SDL_Color){246, 246, 250, 255};
            t->muted      = (SDL_Color){196, 200, 214, 235};
            t->inv_fill   = (SDL_Color){246, 246, 250, 244};
            t->inv_fg     = (SDL_Color){26, 30, 42, 255};
            t->inv_muted  = (SDL_Color){84, 90, 108, 255};
            t->focus_fill = (SDL_Color){246, 246, 250, 244};
            if (is_dark(t)) {
                t->accent = rgb(0xC4432D); t->accent_fg = rgb(0xF4F1EE); t->accent_ink = rgb(0xFF8670);
                t->danger = rgb(0x8A1F1A); t->danger_fg = rgb(0xF4F1EE);
            } else {
                t->accent = rgb(0xEE5236); t->accent_fg = rgb(0xFFFFFF); t->accent_ink = rgb(0xFF8670);
                t->danger = rgb(0xA8221B); t->danger_fg = rgb(0xFFFFFF); t->danger_ink = rgb(0xFF8078);
            }
        }
        g_ready = 1;
    }
    return &g_con[idx];
}
