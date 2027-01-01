/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include <stdint.h>

typedef struct font_ctx font_ctx_t;

/* Phosphor Icons (MIT) codepoints: now only used as icon identifiers
 * (e.g. empty_state_t.icon); they are drawn with core/sprite.c, not FreeType. */
enum {
    PH_BATTERY   = 0xE0C2u,
    PH_BOOK      = 0xE0E6u,
    PH_FFWD      = 0xE6A6u,
    PH_VIDEO     = 0xE792u,
    PH_FILE      = 0xE230u,
    PH_FILE_TEXT = 0xE23Eu,
    PH_FOLDER    = 0xE24Au,
    PH_GAMEPAD   = 0xE26Eu,
    PH_GEAR      = 0xE270u,
    PH_HARD_DRIVE = 0xE29Eu,
    PH_HEART     = 0xE2A8u,
    PH_IMAGE     = 0xE2C4u,
    PH_LIST      = 0xE2F0u,
    PH_SEARCH    = 0xE30Cu,
    PH_MOON      = 0xE330u,
    PH_MUSIC     = 0xE340u,
    PH_PAUSE     = 0xE39Eu,
    PH_PLAY      = 0xE3D0u,
    PH_PLUS      = 0xE3D4u,
    PH_REWIND    = 0xE6A8u,
    PH_PREV      = 0xE5A4u,
    PH_NEXT      = 0xE5A6u,
    PH_SLIDERS   = 0xE434u,
    PH_SPEAKER   = 0xE44Au,
    PH_STOP      = 0xE46Cu,
    PH_WIFI      = 0xE4EAu,
};

/* All text entry points decode UTF-8 (e.g. "·", "−", "×", 3- and 4-byte
 * sequences). A code point the style's face lacks is drawn from the CJK
 * fallback face (Noto Sans CJK SC, core/font_fallback.c: Chinese, Japanese,
 * Korean), opened lazily on first use, at the same px and baseline; measure,
 * ellipsis, centring, wrapping and tabular paths all see the same glyphs. */
/* Decodes one UTF-8 code point and advances *p ('?' for an invalid byte; 0 at
 * the NUL, which is never passed). */
unsigned font_utf8_next(const char **p);
/* 1 when a line may break between code points prev and next without a space:
 * either is Han / kana / CJK punctuation / fullwidth, next is no closing mark
 * and prev no opening bracket (Hangul is spaced and wraps by word). */
int font_can_break(unsigned prev, unsigned next);
font_ctx_t *font_init(void);
void        font_look(font_ctx_t *ctx);   /* once a frame: other letters when the interface changed */
void        font_quit(font_ctx_t *ctx);
/* Glyph cache (core/font_cache.c): every glyph is rasterised once per
 * (style, px) into a white-alpha texture and tinted per draw, so text costs a
 * texture copy per glyph. Bounded (~2600 glyphs, flushed when full) and
 * flushed automatically when a different SDL_Renderer is passed. Call this
 * before SDL_DestroyRenderer so no texture outlives its renderer. */
void        font_flush_cache(font_ctx_t *ctx);

/* style: 0 = Inter Bold (700), 1 = Literata Serif, 2 = Inter Regular (450),
 *        3 = Inter SemiBold (600), 4 = Inter Medium (500), 5 = Inter Bold Italic,
 *        6 = Inter Italic, 7 = Literata Italic, 8 = Literata Bold (reader emphasis).
 *        Italics are sheared instances (the bundled faces have no italic axis);
 *        missing serif variants fall back to Literata, missing italics to upright.
 * Styles 3/4 fall back to Bold when the variable Inter face is unavailable. */
enum { FONT_BOLD = 0, FONT_SERIF = 1, FONT_REGULAR = 2, FONT_SEMIBOLD = 3, FONT_MEDIUM = 4, FONT_BOLD_ITALIC = 5,
       FONT_ITALIC = 6, FONT_SERIF_ITALIC = 7, FONT_SERIF_BOLD = 8 };
/* EXPERIMENT (Console UI pixel accents, off by default): a pixel "display" face.
 * POCKETOS_FONT_PIXEL=<name> (departure, silkscreen, pixelify, jersey, press2p, micro5)
 * loads it from fonts/pixel/; POCKETOS_FONT_PIXEL_USE=clock,greeting,title,keys,battery,
 * time,cc,sticker,system limits the roles (default: all); POCKETOS_FONT_PIXEL_ALL=1
 * routes every Inter style to it. Grid faces are drawn 1-bit at whole multiples of
 * their pixel grid, scaled to match Inter's cap height at the asked px (never below
 * the 20 px floor's cap height); glyphs the face lacks fall back to Inter.
 * Bold Inter styles map to FONT_PIXEL_BOLD (the glyph drawn twice, one grid pixel
 * apart: the classic pixel bold; POCKETOS_FONT_PIXEL_BOLD=0 turns it off).
 * font_disp() returns `style` untouched unless the face is loaded, the role is on
 * and the Console UI is active, so the default rendering is unchanged. */
enum { FONT_PIXEL = 9, FONT_PIXEL_BOLD = 10 };
enum { FONT_MONO = 11 };   /* Geist Mono: sizes and counts in the new look (ui_dots()); Medium elsewhere */
enum { FD_CLOCK, FD_GREETING, FD_TITLE, FD_KEYCAP, FD_BATTERY, FD_TIMECODE, FD_CC, FD_STICKER, FD_SYSTEM,
       FD_COUNT };
int font_disp(const font_ctx_t *ctx, int role, int style);

int font_measure(font_ctx_t *ctx, const char *text, int px_size, int style);
int font_draw(font_ctx_t *ctx, SDL_Renderer *r, const char *text,
              int x, int y, int px_size, int style, SDL_Color col);
int font_draw_ellipsis(font_ctx_t *ctx, SDL_Renderer *r, const char *text,
                       int x, int y, int max_w, int px_size, int style, SDL_Color col);
int font_draw_center(font_ctx_t *ctx, SDL_Renderer *r, const char *text,
                     int cx, int y, int px_size, int style, SDL_Color col);
int font_draw_right(font_ctx_t *ctx, SDL_Renderer *r, const char *text,
                    int rx, int y, int px_size, int style, SDL_Color col);
int font_draw_wrapped(font_ctx_t *ctx, SDL_Renderer *r, const char *text,
                      int x, int y, int max_w, int px_size, int line_h,
                      int style, SDL_Color col);

/* Tabular figures: digits 0-9 use the face's real tabular glyphs ("zero.tf"..
 * "nine.tf", all one advance) so clocks / timecodes / counters do not jitter.
 * Faces without them fall back to widest-digit cells with centred glyphs. */
int font_measure_tnum(font_ctx_t *ctx, const char *text, int px_size, int style);
int font_draw_tnum(font_ctx_t *ctx, SDL_Renderer *r, const char *text,
                   int x, int y, int px_size, int style, SDL_Color col);
int font_draw_tnum_right(font_ctx_t *ctx, SDL_Renderer *r, const char *text,
                         int rx, int y, int px_size, int style, SDL_Color col);

/* Letter-spacing variant: track_px (may be negative, e.g. -0.9 for 28 px
 * titles) is added between glyphs. Returns the advance width. */
int font_measure_spaced(font_ctx_t *ctx, const char *text, int px_size, int style, float track_px);
int font_draw_spaced(font_ctx_t *ctx, SDL_Renderer *r, const char *text, int x, int y,
                     int px_size, int style, SDL_Color col, float track_px);
