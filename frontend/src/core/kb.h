/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* "Keybed" kit: flat, borderless PocketOS components (docs/pocketos-v3-te-mock.html,
 * docs/ux/00-foundations-and-shell.md §3). Hierarchy is tonal fill only; the
 * only strokes are the 2 px `control` edge of overlay panels and the video
 * preview frame. Focus and selection are fills, never a ring or an outline
 * (user decision 2026-12-23): see "focus" below. All shapes are anti-aliased (core/draw.h).
 * Implementation: core/kb.c (keys, focus, rows, chips, panels) and
 * core/kb_media.c (progress, scrub, waveform, battery). */

#include <SDL.h>
#include "core/draw.h"
#include "core/font.h"
#include "core/theme.h"
#include "core/types.h"

/* Geometry tokens (px). */
#define KB_R_KEY      12  /* keys, tabs */
#define KB_R_ROW      14  /* list rows */
#define KB_R_CELL     18  /* cover cells */
#define KB_R_DISP     18  /* display window */
#define KB_R_PANEL    22  /* overlay panels */
#define KB_R_CHIP     10  /* hint chips */
#define KB_PANEL_EDGE  2  /* overlay panel / video frame stroke */
#define KB_CONTENT_H (SCREEN_H - HINTBAR_H)  /* veils stop at the hint bar (706 modern, 696 console) */
#define KB_TABS_Y    (TOPBAR_H + 14)        /* page tab row top: every app uses this */

/* font_draw() takes the top of a px-tall em box (baseline = y + px). This
 * returns the y that centres Inter cap height on `cy`. */
static inline int kb_ty(int cy, int px) { return cy - (int)(px * 0.6365 + 0.5); }

typedef enum {
    KEY_ALPHA = 0, /* surface   / text      : ordinary key, X / Y chips      */
    KEY_MOD,       /* surface_2 / text      : modifier / navigation key      */
    KEY_PRI,       /* accent    / accent_fg : the one primary key (blue)     */
    KEY_ESC,       /* esc       / esc_fg    : leave safely (green, B)        */
    KEY_PLAY,      /* play      / play_fg   : Play / Pause (yellow)          */
    KEY_DNG,       /* danger    / danger_fg : destructive (red), never default focus */
    KEY_INV,       /* text      / bg        : inverse (active tab, selected segment) */
} kb_key_style_t;

SDL_Color kb_key_face(const theme_t *th, kb_key_style_t s);
SDL_Color kb_key_legend(const theme_t *th, kb_key_style_t s);

/* Flat key: one radius-12 face. Focus is a fill, never a stroke (user rule
 * 2026-12-23: no border highlights): the focused key becomes the inverse plate
 * (inv_fill) and a coloured key keeps a bar of its colour at its left edge
 * (so does a chosen KEY_INV, unfocused, on its tonal face). Returns the legend colour to draw labels / icons with: always use
 * it, it flips on focus. kb_key_muted() = the sub-label colour on that key. */
SDL_Color kb_key(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h,
                 kb_key_style_t s, int focused);
/* Same with an explicit radius (e.g. hint chips 10, theme segments). */
SDL_Color kb_key_r(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h,
                   int rad, kb_key_style_t s, int focused);
SDL_Color kb_key_muted(const theme_t *th, int focused);
/* Focus suppression. While an overlay (Control Center, a sheet, a modal) is
 * open, the screen underneath must not show its own focus. Wrap the drawing of
 * the underlying content in kb_focus_suppress(1) ... kb_focus_suppress(0):
 * meanwhile kb_key / kb_key_r / kb_focus_row / kb_focus_cell draw no focus
 * fill (keys keep their face; focused rows/cells look unfocused) and
 * kb_row_fg() / kb_row_muted() / kb_key_muted() return the plain colours. It is a
 * nesting counter, so calls must be balanced; the shell already wraps every
 * screen render while the Control Center is open and resets the counter each
 * frame (kb_focus_suppress_reset). Domains: call kb_focus_suppress(1) before
 * drawing the content behind your own sheet, kb_focus_suppress(0) before
 * drawing the sheet itself. kb_focus_suppressed() reports the current state
 * (for custom focus visuals). Declared in core/draw.h, implemented in draw.c. */
void kb_focus_suppress(int on);
void kb_focus_suppress_reset(void);
int  kb_focus_suppressed(void);

/* Focused row: the inverse plate (inv_fill), radius 14, no stroke. Console ui:
 * the same plate at its own radius with the confirm pop (fun_plate()). */
/* Forget last frame's console focus plate (main.c, before each frame). */
/* The theme as a focused row sees it: text, muted and the coloured inks become
 * the plate's inks, surface / focus_fill the plate itself (opaque, for cover
 * masks). For a row drawn by code that takes one theme. */
theme_t kb_row_theme(const theme_t *th, int focused);
void kb_plate_reset(void);
/* 1 when the box lies on the focus plate drawn this frame: bars and sliders
 * drawn there switch to the plate's inks by themselves. */
int  kb_on_plate(int x, int y, int w, int h);
void kb_focus_row(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h);
/* Focused card (picture + caption): the plate at radius 18 (console 30). Only
 * for cells with a caption on the plate; a bare picture focuses by growing
 * instead (kb_pic_rect + kb_focus_bar below). */
void kb_focus_cell(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h);
/* A row waiting for its second press ("press a again"): the red key in the row's own
 * box and corners, so it never seems to shrink. Returns the ink for its text. */
SDL_Color kb_armed_row(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h, int focused);
/* A bare picture (cover, photo) is never framed. Focused, the caller draws it
 * last, in kb_pic_rect(): the same shape, 10 px larger on each side (console
 * 14), lifted so that at most `room` px below it stay free for the bar.
 * kb_focus_bar() draws the inverse bar under it (y = the grown box's bottom;
 * half of w wide, 6 px thick, console 8). Both do nothing while focus is
 * suppressed. A picture with a caption puts the caption on the plate instead. */
SDL_Rect kb_pic_rect(int x, int y, int w, int h, int room);
void kb_focus_bar(SDL_Renderer *r, const theme_t *th, int x, int y, int w);
/* Row background: focused -> kb_focus_row, else a surface fill at the row
 * radius of the current interface. Draw the row's text with kb_row_fg() /
 * kb_row_muted(): rows focus by inverse fill in both interfaces, so focused
 * text turns light (Frost) or dark (Onyx, Smoke). kb_row_focused() = 1 when
 * the inverse colours apply (focused and focus not suppressed). */
void      kb_row(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h, int focused);
int       kb_row_focused(int focused);
SDL_Color kb_row_fg(const theme_t *th, int focused);
SDL_Color kb_row_muted(const theme_t *th, int focused);
/* Toggle size for the current interface (modern 56 x 30, console 88 x 50). */
int kb_toggle_w(void);
int kb_toggle_h(void);
/* Selected but not focused (settings rail): tonal focus_fill + 5x32 accent_ink
 * bar at the left edge. */
void kb_selected_row(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h);

/* Pill toggle 56x30 at (x, y): off = control pill + bg knob left, on = accent
 * pill + accent_fg knob right. State is the knob position. */
#define KB_TOGGLE_W 56
#define KB_TOGGLE_H 30
void kb_toggle(SDL_Renderer *r, const theme_t *th, int x, int y, int on);
/* Small LED toggle 30x16 (key corner indicator in Now Playing / Control Center). */
void kb_led(SDL_Renderer *r, const theme_t *th, int x, int y, int on);

/* Marker: small rounded-square colour chip (size 14, radius 4 in the mock). */
void kb_marker(SDL_Renderer *r, int x, int y, int size, SDL_Color c);
/* Playing-row chip: 24 px yellow rounded square with a play_fg triangle. */
void kb_play_marker(SDL_Renderer *r, const theme_t *th, int x, int y);

/* Text tabs at (x, y), 44 px tall, 20 px medium labels, 6 px gaps. Active tab
 * is inverse (text fill, bg label, semibold). `right` (nullable) is drawn
 * muted 16 px right-aligned at x + w. Returns the x after the last tab. */
int kb_tabs(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w,
            const char *const *labels, int n, int active, const char *right);

/* Veil (theme veil colour, blended) over (x, y, w, h). */
void kb_veil(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h);
/* Overlay panel box only: bg fill + 2 px control edge, radius 22. */
void kb_panel_box(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h);
/* Modal panel: veil over the content area (0, 0, 1024, 706) + kb_panel_box. */
void kb_panel(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h);

/* Display window: display_bg, radius 18. Draw inside with display_ink /
 * display_muted / display_yellow. A focusable display shows focus by turning
 * its caption block into a display_ink plate (domains/home/home_main.c). */
void kb_display(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h);

/* Section label: muted 16 px medium `left` at x and `right` right-aligned at
 * x + w (either nullable). No rule line. Height 20. */
void kb_section_label(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w,
                      const char *left, const char *right);

/* Hint-bar keycap chip at (x, y), 36 px tall, radius 10, 16 px bold legend.
 * `key` uses the "[Key]" hint vocabulary and is normalised: A = accent,
 * B = esc, X / Y = surface, everything else surface_2; "L1/R1" -> "L1 R1",
 * "F" -> "MENU", "</>" / "Left/Right" -> left-right glyph, "Up/Down" /
 * "Up/Dn" -> up-down glyph, "D-Pad" / "Arrows" -> 4-way glyph. Returns the
 * chip width (draw nothing when r is NULL: measure only). */
int kb_keychip(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, const char *key);
/* Same, drawn on a key of style `on` (kb_key_style_t): a chip that would share
 * that tone takes the other neutral (surface <-> surface_2) so it stays visible. */
int kb_keychip_on(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, const char *key, int on);

/* ASCII lower-case copy: for comparing, and for a word inside a sentence. */
void kb_lower(char *dst, size_t n, const char *src);
/* Chrome words as people write them (user, 2026-12-26): "Toggle Shuffle" -> "Toggle shuffle", "wi-fi" -> "Wi-Fi". Short
 * words in capitals (USB, L1) stay. dst may be src. */
void kb_sentence(char *dst, size_t n, const char *src);
void kb_upper(char *dst, size_t n, const char *src);   /* file types: "MP3" */
void kb_copy(char *dst, size_t n, const char *src);    /* as it is, cut to fit */

/* ---- core/kb_media.c ---- */

/* Progress bar: 10 px track pill + text-ink fill (frac 0..1). */
void kb_progress(SDL_Renderer *r, const theme_t *th, int x, int y, int w, double frac);
/* Slider: progress + 22 px text-ink round thumb at the fill end (cy = y + 5). */
void kb_slider(SDL_Renderer *r, const theme_t *th, int x, int y, int w, double frac);
/* Scrub ruler (46 px tall): 12 px track at y + 4, ink fill, 26 px yellow round
 * playhead with a 3 px bg halo, n_labels muted 16 px time labels at y + 28
 * spread evenly (first left-aligned, last right-aligned). labels nullable. */
void kb_scrub(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w,
              double frac, const char *const *labels, int n_labels);
/* Waveform on a display window: n bars of bar_w px with gap px, heights from
 * peaks[] (0..255, min 6 px), vertically centred in h. Bars before frac are
 * display_ink, the head bar is display_yellow at full height, the rest
 * display_muted. Returns the drawn width. */
int  kb_waveform(SDL_Renderer *r, const theme_t *th, int x, int y, int h,
                 const Uint8 *peaks, int n, int bar_w, int gap, double frac);
/* Deterministic stand-in peaks (the mock's formula) when no real peaks exist. */
void kb_wave_synth(Uint8 *out, int n, unsigned seed);
/* Battery at (x, y): 36 x 18 shell (2 px `text` ring, radius 5) + 3 x 8 terminal,
 * inner fill proportional to pct (28 x 10 max, min 4 px). The fill is `text`,
 * or `danger_ink` at <= KB_BATTERY_LOW when not charging; pct < 0 draws it
 * empty. charging lays the bolt over the shell with a `bg`-coloured cut-out
 * (bg = the surface under the glyph; it overhangs the shell by 3 px above and
 * below). Never an accent. Returns the width (KB_BATTERY_W). */
#define KB_BATTERY_W   40
#define KB_BATTERY_H   18
#define KB_BATTERY_LOW 15
int  kb_battery(SDL_Renderer *r, const theme_t *th, int x, int y, int pct, int charging, SDL_Color bg);

/* ---- core/kb_slide.c (focus motion, check mark, console cells) ---- */

/* Sliding focus plate (console ui focus form 1, "the fill is a plate under the
 * content, so it slides between rows"). Usage per frame:
 *   1. draw every row / cell background unfocused: kb_row(r, th, x, y, w, h, 0);
 *   2. kb_focus_slide(r, th, &slide, fx, fy, fw, fh)  (the focused box);
 *   3. draw the contents with kb_row_fg(th, i == sel) / kb_row_muted(...).
 * The plate tweens position and size to the focused box (MO_FOCUS); the first
 * call, motion off, or kb_slide_jump() land at once. Modern ui: plain
 * kb_focus_row at the target (no slide). Draws nothing while focus is
 * suppressed. Keep one kb_slide_t per list (static, zero-initialised). */
#include "core/motion.h"
typedef struct { motion_t x, y, w, h; } kb_slide_t;
void kb_focus_slide(SDL_Renderer *r, const theme_t *th, kb_slide_t *s, int x, int y, int w, int h);
/* Same, drawn dy px off the tween (the v5 lift of a focused tile, fun_lift()):
 * the tween still targets (x, y), so the lift never restarts the slide. */
void kb_focus_slide_dy(SDL_Renderer *r, const theme_t *th, kb_slide_t *s, int x, int y, int w, int h, int dy);
/* Next kb_focus_slide lands without a tween (paging, opening a list). */
void kb_slide_jump(kb_slide_t *s);
/* Sheet / dialog entrance: call every frame with open = 1 while the sheet is
 * shown (0 when not); returns the y offset to add to the panel: it rises
 * 40 px on open (MO_SHEET), 0 when settled or motion is reduced / off.
 * kb_sheet_veil() gives 0..1 for fading the veil in. One static per sheet. */
typedef struct { motion_t m; int was; } kb_sheet_t;
int   kb_sheet_dy(kb_sheet_t *s, int open);
float kb_sheet_veil(kb_sheet_t *s);
/* Check mark (two strokes) centred on (cx, cy), `size` px box (24..40). */
void kb_check(SDL_Renderer *r, int cx, int cy, int size, SDL_Color c);
/* Console ui progress / slider track: `h` px pill (18 in the mock), track
 * fill `bg`, value fill `fg` (frac 0..1, min one pill end when > 0). */
void kb_bar(SDL_Renderer *r, int x, int y, int w, int h, double frac, SDL_Color bg, SDL_Color fg);

/* ---- core/kb_signal.c (docs/ux/network-settings.md §2) ---- */

/* Wi-Fi level 0..4 from a dBm reading with 3 dB hysteresis: rises as soon as
 * the reading reaches a threshold (-55 / -67 / -78), falls only 3 dB below it.
 * prev_level 0 = no history. dbm >= 0 means no reading (level 0). */
int         net_signal_level(int prev_level, int dbm);
/* "excellent" / "good" / "fair" / "weak", "" for 0. */
const char *net_signal_word(int level);
/* Wi-Fi fan (dot + three arcs), top-left at (x, y). level 1..4 lights the dot
 * and then the arcs from the inside out (lit = text, unlit = control); 0 = all
 * unlit (on, not connected); KB_WIFI_OFF = unlit fan with a muted slash.
 * small = top bar (26 x 20), else list / sheet (34 x 26). */
void        kb_wifi(SDL_Renderer *r, const theme_t *th, int x, int y, int level, int small);
#define KB_WIFI_OFF (-2)
#define KB_WIFI_W   34
#define KB_WIFI_H   26
#define KB_WIFI_SW  26
#define KB_WIFI_SH  20
