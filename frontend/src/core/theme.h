/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>

/* The 3 official PocketOS "Keybed" themes (docs/ux/00-foundations-and-shell.md
 * §3.1, source of truth docs/pocketos-v3-te-mock.html). FLAT by default:
 * hierarchy is tonal fill steps only (case -> key -> band). The only strokes
 * (border budget, §3.2): the 2 px `control` edge of overlay panels (dialogs,
 * Control Center, sheets, toasts) and the video preview frame. Focus is a
 * fill, never a stroke: the inverse plate (inv_fill / inv_fg / inv_muted). Four accents, one job each: accent (blue) = confirm / A /
 * primary / on; esc (green) = back / B; play (yellow) = playback; danger
 * (red) = volume knob + destructive. The focus plate is never an accent.
 * App icons keep one figure/ground in every theme (light body, dark details,
 * same accents): Frost outlines a white body in ink; the dark themes merge
 * outline and body into one solid soft-grey shape instead of inverting the
 * line art to light-on-dark (icon_line / icon_body / icon_ink).
 * Legacy aliases kept for existing call sites: focus = focus_fill,
 * border = track, border_strong = control, ok = esc_ink. */
typedef struct {
    const char *name;
    SDL_Color bg;             /* case: canvas, hint bar, panel fill, toggle-off knob */
    SDL_Color band;           /* top band (70 px), no rule line */
    SDL_Color surface;        /* alpha key face, cards, X / Y hint chips */
    SDL_Color surface_2;      /* modifier key face (sage), L1 R1 / MENU / arrow chips */
    SDL_Color track;          /* decorative tonal tracks and wells (progress track, strips) */
    SDL_Color control;        /* meaningful grey (>= 3:1): toggle-off pill, unlit ticks,
                                 2 px overlay-panel edge, video preview frame */
    SDL_Color focus_fill;     /* tonal fill: selected but not focused (rail item, mats) */
    SDL_Color focus;          /* legacy alias = focus_fill */
    SDL_Color inv_fill;       /* the focus plate: inverse fill on rows, cells and keys, achromatic */
    SDL_Color inv_fg;         /* text and icons on inv_fill */
    SDL_Color inv_muted;      /* sub-label on inv_fill (>= 4.5:1) */
    SDL_Color border;         /* legacy alias = track (subtle divider / outline) */
    SDL_Color border_strong;  /* legacy alias = control */
    SDL_Color text;           /* ink: text, progress fill, slider thumb, inverse chip */
    SDL_Color muted;          /* secondary ink, small labels, index numbers */
    SDL_Color accent;         /* blue fill: A chip, primary key, toggle-on pill */
    SDL_Color accent_fg;      /* legend on blue; toggle-on knob */
    SDL_Color accent_ink;     /* blue as text / bar on a non-accent surface */
    SDL_Color esc;            /* green fill: B chip */
    SDL_Color esc_fg;         /* legend on green (dark ink) */
    SDL_Color esc_ink;        /* green as text (ok status) */
    SDL_Color ok;             /* legacy alias = esc_ink */
    SDL_Color play;           /* yellow fill: Play / Pause key, playhead, playing chip */
    SDL_Color play_fg;        /* legend / glyph on yellow (dark ink) */
    SDL_Color danger;         /* red fill: volume knob, destructive key */
    SDL_Color danger_fg;      /* legend on red */
    SDL_Color danger_ink;     /* red as text (errors, warnings) */
    SDL_Color display_bg;     /* dark display window (Now Playing, mini player, timecode) */
    SDL_Color display_ink;    /* display text, played waveform bars */
    SDL_Color display_muted;  /* display secondary text, unplayed waveform bars */
    SDL_Color display_line;   /* display tracks (decorative) */
    SDL_Color display_yellow; /* play state / playhead inside the display */
    SDL_Color display_red;    /* volume mark inside the display */
    SDL_Color icon_line;      /* app icon outline + bare strokes (= icon_body in dark themes) */
    SDL_Color icon_body;      /* app icon body fill: white in Frost, soft grey (never white) in dark */
    SDL_Color icon_ink;       /* app icon details on the body: dark in every theme */
    SDL_Color icon_esc;       /* green mark on the icon body (clock hand) */
    SDL_Color veil;           /* overlay veil behind panels (has alpha; blend it) */
    SDL_Color ebook_bg;       /* reader paper */
    SDL_Color ebook_text;     /* reader ink */
    SDL_Color ebook_muted;    /* reader secondary ink (page numbers) */
    SDL_Color fam_blue;       /* blue colour family (tiles, stickers); {0} = accent (core/fun_color.c) */
} theme_t;

#define TH_RGB(h) {(Uint8)(((h) >> 16) & 0xFF), (Uint8)(((h) >> 8) & 0xFF), (Uint8)((h) & 0xFF), 255}

static const theme_t THEMES[] = {
    {   /* 0. Frost (light, default): white band and keys on a very light grey case */
        .name = "Frost",
        .bg = TH_RGB(0xE8EAE9), .band = TH_RGB(0xFFFFFF), .surface = TH_RGB(0xFFFFFF),
        .surface_2 = TH_RGB(0xC4CCC8), .track = TH_RGB(0xD3D7D5), .control = TH_RGB(0x7C8381),
        .focus_fill = TH_RGB(0xFFFFFF), .focus = TH_RGB(0xFFFFFF), .inv_fill = TH_RGB(0x1C201F), .inv_fg = TH_RGB(0xF4F5F4), .inv_muted = TH_RGB(0xB4BAB7),
        .border = TH_RGB(0xD3D7D5), .border_strong = TH_RGB(0x7C8381),
        .text = TH_RGB(0x1C201F), .muted = TH_RGB(0x4A504E),
        .accent = TH_RGB(0x2F62D0), .accent_fg = TH_RGB(0xFFFFFF), .accent_ink = TH_RGB(0x2857BE),
        .esc = TH_RGB(0x4CAC45), .esc_fg = TH_RGB(0x1C201F), .esc_ink = TH_RGB(0x1F7322),
        .ok = TH_RGB(0x1F7322),
        .play = TH_RGB(0xF5C400), .play_fg = TH_RGB(0x1C201F),
        .danger = TH_RGB(0xD23227), .danger_fg = TH_RGB(0xFFFFFF), .danger_ink = TH_RGB(0xBC2A20),
        .display_bg = TH_RGB(0x161718), .display_ink = TH_RGB(0xF2F4F3),
        .display_muted = TH_RGB(0xA3A9A7), .display_line = TH_RGB(0x343637),
        .display_yellow = TH_RGB(0xF8C800), .display_red = TH_RGB(0xF0554A),
        .icon_line = TH_RGB(0x1C201F), .icon_body = TH_RGB(0xFFFFFF), .icon_ink = TH_RGB(0x1C201F),
        .icon_esc = TH_RGB(0x1F7322),
        .veil = {255, 255, 255, 219},               /* rgba(255,255,255,.86) */
        .ebook_bg = TH_RGB(0xF7F5EE), .ebook_text = TH_RGB(0x1C1B18), .ebook_muted = TH_RGB(0x6E695F),
    },
    {   /* 1. Onyx (night): near-black case, charcoal keys, soft grey legends; no white */
        .name = "Onyx",
        .bg = TH_RGB(0x18181A), .band = TH_RGB(0x2D2D2F), .surface = TH_RGB(0x2D2D2F),
        .surface_2 = TH_RGB(0x414143), .track = TH_RGB(0x3E3E40), .control = TH_RGB(0x7C7C7E),
        .focus_fill = TH_RGB(0x2D2D2F), .focus = TH_RGB(0x2D2D2F), .inv_fill = TH_RGB(0xC4C4C0), .inv_fg = TH_RGB(0x101011), .inv_muted = TH_RGB(0x3A3A3C),
        .border = TH_RGB(0x3E3E40), .border_strong = TH_RGB(0x7C7C7E),
        .text = TH_RGB(0xD2D2CE), .muted = TH_RGB(0x9A9A97),
        .accent = TH_RGB(0x2F5EC0), .accent_fg = TH_RGB(0xE6E6E2), .accent_ink = TH_RGB(0x7C9DE6),
        .esc = TH_RGB(0x46A040), .esc_fg = TH_RGB(0x111213), .esc_ink = TH_RGB(0x5BB354),
        .ok = TH_RGB(0x5BB354),
        .play = TH_RGB(0xE0B400), .play_fg = TH_RGB(0x111213),
        .danger = TH_RGB(0xB8302A), .danger_fg = TH_RGB(0xE6E6E2), .danger_ink = TH_RGB(0xE8857B),
        .display_bg = TH_RGB(0x060607), .display_ink = TH_RGB(0xCDCDC9),
        .display_muted = TH_RGB(0x8F8F8C), .display_line = TH_RGB(0x252527),
        .display_yellow = TH_RGB(0xE0B400), .display_red = TH_RGB(0xE0564C),
        .icon_line = TH_RGB(0xB4B4B0), .icon_body = TH_RGB(0xB4B4B0), .icon_ink = TH_RGB(0x18181A),
        .icon_esc = TH_RGB(0x1E6E22),
        .veil = {6, 6, 7, 224},                     /* rgba(6,6,7,.88) */
        .ebook_bg = TH_RGB(0x161513), .ebook_text = TH_RGB(0xCFCBC2), .ebook_muted = TH_RGB(0x8E8A82),
    },
    {   /* 2. Smoke (dim rooms): mid-charcoal case, graphite keys, soft grey legends */
        .name = "Smoke",
        .bg = TH_RGB(0x353535), .band = TH_RGB(0x474747), .surface = TH_RGB(0x474747),
        .surface_2 = TH_RGB(0x595959), .track = TH_RGB(0x575757), .control = TH_RGB(0x989898),
        .focus_fill = TH_RGB(0x474747), .focus = TH_RGB(0x474747), .inv_fill = TH_RGB(0xC8C8C4), .inv_fg = TH_RGB(0x1E1E1E), .inv_muted = TH_RGB(0x424242),
        .border = TH_RGB(0x575757), .border_strong = TH_RGB(0x989898),
        .text = TH_RGB(0xD4D4D0), .muted = TH_RGB(0xB8B8B5),
        .accent = TH_RGB(0x2F5EC0), .accent_fg = TH_RGB(0xE6E6E2), .accent_ink = TH_RGB(0x8AA8EA),
        .esc = TH_RGB(0x46A040), .esc_fg = TH_RGB(0x111213), .esc_ink = TH_RGB(0x68BE60),
        .ok = TH_RGB(0x68BE60),
        .play = TH_RGB(0xE0B400), .play_fg = TH_RGB(0x111213),
        .danger = TH_RGB(0xB8302A), .danger_fg = TH_RGB(0xE6E6E2), .danger_ink = TH_RGB(0xEE958B),
        .display_bg = TH_RGB(0x232323), .display_ink = TH_RGB(0xCFCFCB),
        .display_muted = TH_RGB(0x9C9C99), .display_line = TH_RGB(0x343434),
        .display_yellow = TH_RGB(0xE0B400), .display_red = TH_RGB(0xE0564C),
        .icon_line = TH_RGB(0xC2C2BE), .icon_body = TH_RGB(0xC2C2BE), .icon_ink = TH_RGB(0x2A2A2A),
        .icon_esc = TH_RGB(0x1E6E22),
        .veil = {28, 28, 28, 224},                  /* rgba(28,28,28,.88) */
        .ebook_bg = TH_RGB(0x2B2A28), .ebook_text = TH_RGB(0xD4D0C6), .ebook_muted = TH_RGB(0xA09A8E),
    },
};

#undef TH_RGB

#define THEME_COUNT ((int)(sizeof(THEMES) / sizeof(THEMES[0])))

/* Console UI's variant of a theme (core/theme_con.c): the accent (A chip, primary
 * key, toggle-on) is the brand coral of the logo's "OS", destructive red is
 * deepened to stay apart from it, and the blue colour family keeps the theme's
 * blue (user decision 2026-12-12). Modern UI uses THEMES[] as is. */
const theme_t *theme_console(int idx);
