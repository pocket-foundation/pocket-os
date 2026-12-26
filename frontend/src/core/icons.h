/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include "core/draw.h"

/* Crisp flat geometric icons drawn with SDL2 primitives (zero external assets) */

static inline void icon_play(SDL_Renderer *r, int cx, int cy, int sz, SDL_Color c) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    int h = sz / 2;
    for (int i = 0; i < sz; ++i) {
        int span = (sz - i) * h / sz;
        SDL_RenderDrawLine(r, cx - h + i, cy - span, cx - h + i, cy + span);
    }
}

static inline void icon_pause(SDL_Renderer *r, int cx, int cy, int sz, SDL_Color c) {
    int bw = sz / 3;
    int gap = sz / 5;
    draw_rrect(r, cx - gap - bw, cy - sz / 2, bw, sz, 2, c);
    draw_rrect(r, cx + gap,      cy - sz / 2, bw, sz, 2, c);
}

static inline void icon_stop(SDL_Renderer *r, int cx, int cy, int sz, SDL_Color c) {
    draw_rrect(r, cx - sz / 2, cy - sz / 2, sz, sz, 3, c);
}

static inline void icon_prev(SDL_Renderer *r, int cx, int cy, int sz, SDL_Color c) {
    int h = sz / 2;
    draw_rect(r, cx - h, cy - h, 3, sz, c);
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    for (int i = 0; i < sz - 4; ++i) {
        int span = i * h / (sz - 4);
        SDL_RenderDrawLine(r, cx - h + 4 + i, cy - span, cx - h + 4 + i, cy + span);
    }
}

static inline void icon_next(SDL_Renderer *r, int cx, int cy, int sz, SDL_Color c) {
    int h = sz / 2;
    draw_rect(r, cx + h - 3, cy - h, 3, sz, c);
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    for (int i = 0; i < sz - 4; ++i) {
        int span = (sz - 4 - i) * h / (sz - 4);
        SDL_RenderDrawLine(r, cx - h + i, cy - span, cx - h + i, cy + span);
    }
}

static inline void icon_plus(SDL_Renderer *r, int cx, int cy, int sz, SDL_Color c) {
    int h = sz / 2;
    draw_rect(r, cx - h, cy - 2, sz, 4, c);
    draw_rect(r, cx - 2, cy - h, 4, sz, c);
}

static inline void icon_gamepad(SDL_Renderer *r, int x, int y, SDL_Color c) {
    draw_outline(r, x, y + 4, 28, 18, 2, c);
    draw_rect(r, x + 5, y + 12, 7, 2, c);
    draw_rect(r, x + 8, y + 9,  2, 8, c);
    draw_rect(r, x + 18, y + 10, 3, 3, c);
    draw_rect(r, x + 21, y + 13, 3, 3, c);
}

static inline void icon_folder(SDL_Renderer *r, int x, int y, SDL_Color c) {
    draw_rect(r, x, y + 3, 12, 4, c);
    draw_outline(r, x, y + 7, 28, 17, 2, c);
}

static inline void icon_music(SDL_Renderer *r, int x, int y, SDL_Color c) {
    draw_rect(r, x + 9,  y + 3, 15, 3, c);
    draw_rect(r, x + 9,  y + 3, 3, 16, c);
    draw_rect(r, x + 21, y + 3, 3, 14, c);
    draw_rrect(r, x + 3,  y + 16, 8, 7, 3, c);
    draw_rrect(r, x + 15, y + 14, 8, 7, 3, c);
}

static inline void icon_video(SDL_Renderer *r, int x, int y, SDL_Color c) {
    draw_outline(r, x, y + 3, 28, 20, 2, c);
    icon_play(r, x + 15, y + 13, 10, c);
}

static inline void icon_book(SDL_Renderer *r, int x, int y, SDL_Color c) {
    draw_outline(r, x + 3, y + 2, 22, 22, 2, c);
    draw_rect(r, x + 8, y + 2, 2, 22, c);
    draw_rect(r, x + 13, y + 8, 8, 2, c);
    draw_rect(r, x + 13, y + 13, 6, 2, c);
}

/* Crisp 2px-thick 45-degree geometric chevrons centered at (cx, cy). */
static inline void icon_chevron_left(SDL_Renderer *r, int cx, int cy, int sz, SDL_Color c) {
    int h = sz / 2;
    if (h < 2) h = 2;
    int x0 = cx - h / 2;
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    for (int t = 0; t < 3; ++t) {
        SDL_RenderDrawLine(r, x0 + t, cy, x0 + h + t, cy - h);
        SDL_RenderDrawLine(r, x0 + t, cy, x0 + h + t, cy + h);
    }
}

static inline void icon_chevron_right(SDL_Renderer *r, int cx, int cy, int sz, SDL_Color c) {
    int h = sz / 2;
    if (h < 2) h = 2;
    int x0 = cx + h / 2;
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    for (int t = 0; t < 3; ++t) {
        SDL_RenderDrawLine(r, x0 - t, cy, x0 - h - t, cy - h);
        SDL_RenderDrawLine(r, x0 - t, cy, x0 - h - t, cy + h);
    }
}
