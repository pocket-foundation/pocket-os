/* SPDX-License-Identifier: AGPL-3.0-only */
/* Console UI theme variants: brand-coral accent; the focus plate stays ink (soft black in Frost) (see core/theme.h theme_console). */
#include "core/theme.h"

static theme_t g_con[THEME_COUNT];
static int     g_ready;

static SDL_Color rgb(unsigned v) { SDL_Color c = {(Uint8)(v >> 16), (Uint8)(v >> 8), (Uint8)v, 255}; return c; }

static int is_dark(const theme_t *t) {
    return (t->bg.r * 299 + t->bg.g * 587 + t->bg.b * 114) / 1000 < 90;
}

const theme_t *theme_console(int idx) {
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
