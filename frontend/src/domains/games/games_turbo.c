/* SPDX-License-Identifier: AGPL-3.0-only */
/* Turbo's light and mark (games_turbo.h). The buttons themselves: retroarch_turbo.c. */
#include "domains/games/games_turbo.h"
#include "domains/games/games_ff.h"
#include "domains/games/games_icons.h"
#include "domains/games/games_mark_dots.h"
#include "domains/games/retroarch_abi.h"
#include "domains/games/retroarch_duo.h"
#include "domains/games/retroarch_input.h"
#include "domains/games/retroarch_turbo.h"
#include "core/draw.h"
#include "core/hold.h"
#include "core/leds.h"
#include "core/prefs.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

static const struct { int lr; const char *name; } BTN[] = {
    {LR_A, "A"}, {LR_B, "B"}, {LR_X, "X"}, {LR_Y, "Y"}, {LR_L, "L1"}, {LR_R, "R1"}, {LR_L2, "L2"}, {LR_R2, "R2"}};
#define NBTN ((int)(sizeof(BTN) / sizeof(BTN[0])))
#define REMIND_MS 3000u

static Uint32 g_remind;    /* the mark also says how to stop it until then */
static int g_layer;

int games_turbo_key(void) { int k = prefs_get()->turbo_key; return k == 2 || (hold_fkeys_busy() >> k & 1u) ? 0 : k + 1; }
const char *games_turbo_key_name(void) { return games_turbo_key() == 2 ? "F2" : "F1"; }

const char *games_turbo_btn(int lr) {
    for (int i = 0; i < NBTN; ++i) if (BTN[i].lr == lr) return BTN[i].name;
    return "";
}

static int is_on(int i) { return (int)(ra_turbo_on() >> BTN[i].lr & 1u); }

const char *games_turbo_names(char *out, size_t cap) {
    int n = 0, k = 0;
    size_t o = 0;
    out[0] = '\0';
    for (int i = 0; i < NBTN; ++i) n += is_on(i);
    for (int i = 0; i < NBTN; ++i) {
        if (!is_on(i)) continue;
        int w = snprintf(out + o, cap - o, "%s%s", !k ? "" : k == n - 1 ? " and " : ", ", BTN[i].name);
        ++k;
        if (w < 0 || (size_t)w >= cap - o) break;
        o += (size_t)w;
    }
    return out;
}

/* What there is to say stands in the mark, never in a note of its own (user decision 2026-12-31). */
static int g_say; static Uint32 g_say_until;   /* RA_TB_ASK, HOWTO, OFF: while nothing repeats */
static int saying(void) { return !ra_turbo_on() && g_say && (Sint32)(g_say_until - SDL_GetTicks()) > 0 ? g_say : 0; }
static void say(int event) { g_say = event; g_say_until = SDL_GetTicks() + (event == RA_TB_OFF ? 1500u : REMIND_MS); }

void games_turbo_frame(app_ctx_t *ctx, int playing) {
    (void)ctx;
    ra_in_turbo_key(games_turbo_key());
    ra_duo_f2_set(games_turbo_key() != 2 && !(hold_fkeys_busy() >> 1 & 1u));
    if (ra_turbo_on() && !games_turbo_key()) ra_turbo_set(0);   /* switched off in Settings meanwhile */
    int e = ra_turbo_event();
    if (playing && (e == RA_TB_CHANGED || ra_turbo_pressed())) g_remind = (SDL_GetTicks() + REMIND_MS) | 1u;   /* it starts, or is pressed although it repeats: forgotten? */
    if (playing && e != RA_TB_NONE) say(e == RA_TB_CHANGED ? 0 : e);
    leds_blink(playing && ra_turbo_on() ? games_turbo_key() : 0);
}

int games_turbo_action(app_ctx_t *ctx, input_action_t act) {
    int k = games_turbo_key();
    if (!ra_turbo_on() || !((act == ACT_F1 && k == 1) || (act == ACT_F2 && k == 2))) return 0;
    (void)ctx;
    ra_turbo_set(0);
    return 1;
}

void games_turbo_end(void) { ra_turbo_set(0); g_remind = 0; g_say = 0; leds_blink(0); }

/* ---- the mark: capitals of the pixel face, like fast forward's ---- */
#define MK_H 40
#define MK_Y 20
#define MK_S 3
#define MK_PAD 12

static int asks(void) { return g_remind && (Sint32)(g_remind - SDL_GetTicks()) > 0; }
unsigned games_turbo_mark_value(void) { return ra_turbo_on() ? ra_turbo_on() << 2 | (asks() ? 2u : 0u) | 1u : (unsigned)saying() * 2u; }
void games_turbo_mark_layer(int on) { g_layer = on; }
int games_turbo_mark_shown(void) { return games_turbo_mark_value() && !g_layer; }
int games_turbo_mark_changed(void) {
    static unsigned last;
    unsigned now = g_layer ? 0 : games_turbo_mark_value() * 64u + (unsigned)games_ff_mark_w();   /* it stands beside the other */
    int ch = now != last;
    last = now;
    return ch;
}

typedef void (*rect_fn)(void *to, int x, int y, int w, int h, SDL_Color c);

static int word(const char *s, int x, rect_fn put, void *to, int y, SDL_Color c) {   /* returns the end; put NULL = only measures */
    for (; *s; ++s) {
        const unsigned char *g = *s == ' ' ? NULL : games_icon_glyph(*s);
        for (int k = 0; put && g && k < 35; ++k)
            if (g[k / 5] >> (4 - k % 5) & 1) put(to, x + k % 5 * MK_S, y + k / 5 * MK_S, MK_S, MK_S, c);
        x += (g ? 6 : 3) * MK_S;
    }
    return x;
}

static void paint(rect_fn put, void *to, SDL_Color ink, SDL_Color fill) {
    char t[48] = "TURBO";
    for (int i = 0; i < NBTN; ++i)
        if (is_on(i)) { size_t n = strlen(t); snprintf(t + n, sizeof(t) - n, " %s", BTN[i].name); }
    const char *key = games_turbo_key_name(), *how = "TO STOP PRESS";
    char hold[40];
    int said = saying(), ask = ra_turbo_on() ? asks() : said == RA_TB_ASK || said == RA_TB_HOWTO, chip = ra_turbo_on() != 0;
    if (said == RA_TB_OFF) snprintf(t, sizeof(t), "TURBO OFF");
    else if (said == RA_TB_ASK) how = "PRESS A BUTTON";
    else if (said == RA_TB_HOWTO) { snprintf(hold, sizeof(hold), "HOLD %s AND PRESS A BUTTON", key); how = hold; }
    int w = word(t, 0, NULL, NULL, 0, ink) - MK_S + 2 * MK_PAD, kw = 11 * MK_S + 12;
    if (ask) w += 18 + word(how, 0, NULL, NULL, 0, ink) - MK_S + (chip ? 12 + kw : 0);
    int ff = games_ff_mark_w(), x0 = SCREEN_W - 20 - w - (ff ? ff + 8 : 0), ty = MK_Y + (MK_H - 7 * MK_S) / 2;
    put(to, x0, MK_Y, w, MK_H, fill);
    int x = word(t, x0 + MK_PAD, put, to, ty, ink) - MK_S;
    if (!ask) return;
    x = word(how, x + 18, put, to, ty, ink) - MK_S + 12;
    if (!chip) return;
    put(to, x, MK_Y + 5, kw, MK_H - 10, ink);
    word(key, x + 6, put, to, ty, fill);
}

/* The new look: a dark plate, an orange bolt while something repeats, the same words. */
static gmark_t g_dots;
static const gmark_t *dots(void) {
    static const unsigned char bolt[9] = {0x06, 0x0C, 0x18, 0x3E, 0x1C, 0x18, 0x30, 0x20, 0x00};
    unsigned key = games_turbo_mark_value() << 2 | (unsigned)games_turbo_key();
    if (g_dots.px && g_dots.key == key) return &g_dots;
    char t[48] = "TURBO", how[48] = "";
    int said = saying(), on = ra_turbo_on() != 0;
    for (int i = 0; i < NBTN; ++i)
        if (is_on(i)) { size_t n = strlen(t); snprintf(t + n, sizeof(t) - n, " %s", BTN[i].name); }
    if (on && asks()) snprintf(how, sizeof(how), "TO STOP PRESS %s", games_turbo_key_name());
    else if (said == RA_TB_OFF) snprintf(t, sizeof(t), "TURBO OFF");
    else if (said == RA_TB_ASK) snprintf(how, sizeof(how), "PRESS A BUTTON");
    else if (said == RA_TB_HOWTO) snprintf(how, sizeof(how), "HOLD %s AND PRESS A BUTTON", games_turbo_key_name());
    int x = 14 + 7 * GMK_P + 6, w = gmk_word(NULL, t, x, GMK_INK) - GMK_P;
    if (how[0]) w = gmk_word(NULL, how, w + 18, GMK_MUTED) - GMK_P;
    gmk_begin(&g_dots, w + 16, GMK_DARK);
    gmk_rows(&g_dots, bolt, 7, 8, 14, on ? GMK_LIVE : GMK_MUTED);
    x = gmk_word(&g_dots, t, x, GMK_INK) - GMK_P;
    if (how[0]) gmk_word(&g_dots, how, x + 18, GMK_MUTED);
    g_dots.key = key;
    return &g_dots;
}

static void put_sdl(void *to, int x, int y, int w, int h, SDL_Color c) {
    if (h == MK_H) draw_rrect(to, x, y, w, h, 10, c);
    else if (h > MK_S) draw_rrect(to, x, y, w, h, 7, c);
    else draw_rect(to, x, y, w, h, c);
}

void games_turbo_mark(app_ctx_t *ctx, SDL_Renderer *r) {
    if (games_turbo_mark_value() && ui_dots()) { dots(); gmk_show(&g_dots, r, SCREEN_W - GMK_X - g_dots.w); return; }
    if (games_turbo_mark_value()) paint(put_sdl, r, app_theme(ctx)->display_bg, app_theme(ctx)->play);
}

typedef struct { unsigned char *mem; int stride; } page_t;
static void put_mem(void *to, int x, int y, int w, int h, SDL_Color c) {
    page_t *p = to;
    uint32_t v = 0xFF000000u | (uint32_t)c.r << 16 | (uint32_t)c.g << 8 | c.b;
    if (x < 0) { w += x; x = 0; }
    for (int j = 0; j < h; ++j) {
        uint32_t *row = (uint32_t *)(void *)(p->mem + (size_t)(y + j) * (size_t)p->stride);
        for (int i = 0; i < w; ++i) row[x + i] = v;
    }
}

void games_turbo_mark_direct(void *mem, int stride, int w, int h) {
    if (!games_turbo_mark_shown() || !mem || w < SCREEN_W || h < MK_Y + MK_H) return;
    if (ui_dots()) { const gmark_t *m = dots(); gmk_copy(m, mem, stride, SCREEN_W - GMK_X - m->w); return; }
    int ti = prefs_get()->theme_idx % THEME_COUNT;
    const theme_t *th = ui_console() ? theme_console(ti) : &THEMES[ti];
    page_t p = {mem, stride};
    paint(put_mem, &p, th->display_bg, th->play);
}
