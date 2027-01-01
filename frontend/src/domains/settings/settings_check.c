/* SPDX-License-Identifier: AGPL-3.0-only */
/* "Check the controls": the page (settings_check.h). On the handheld the buttons come through their own pipe
 * (core/pad_test.h), so none of them does its usual job; without that pipe (desktop) each action counts as a press and B
 * leaves at once. The pipe is open only while the page can be seen: in the dark and on the lock screen buttons work as ever. */
#include "domains/settings/settings_check.h"
#include "domains/settings/ctrl_conf.h"
#include "core/dev_mode.h"
#include "core/idle.h"
#include "core/leds.h"
#include "core/pad_test.h"
#include "core/sfx.h"
#include "platform/platform.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static int          g_open, g_live, g_more, g_switch_known, g_whole, g_loading;
static long         g_lit_from;     /* when pocket-led was asked for the lights */
static long         g_skip;         /* tests: time that went by at once */
static ck_state_t   g_st;
static ctrl_stick_t g_cal[2];
static unsigned     g_lit[PLAT_LEDS];

static long now_(void) { return (long)SDL_GetTicks() + g_skip; }

void check_open(void) {
    ctrl_sticks_load(g_cal);
    g_open = g_more = g_whole = g_loading = 1;
    g_switch_known = 0;
    g_skip = 100000;
    ck_reset(&g_st, now_());
}

static void rest(void) {
    pad_test_close();
    leds_test(0);
    g_live = 0;
}

static void shut(void) {
    rest();
    ck_draw_free();
    g_open = 0;
}

/* As a game gets it, but without the deadzone: a stick that rests beside the middle must show. */
static void stick(int right, int rx, int ry, long now) {
    ctrl_stick_t c = g_cal[right];
    float x, y;
    c.dz = 0;
    ctrl_stick_scale(&c, rx, ry, &x, &y);
    ck_stick(&g_st, right, x, y, now);
}

static void lights(void) {   /* the ring as far as the stick is pushed, a key while it is down */
    static const int KEY[PLAT_LEDS][2] = {{CK_L3, CK_L3}, {CK_R3, CK_R3}, {CK_F1, CK_F1}, {CK_F2, CK_F2}, {CK_L1, CK_L2}, {CK_R1, CK_R2}};
    unsigned rgb[PLAT_LEDS];
    for (int i = 0; i < PLAT_LEDS; ++i) {
        float v = g_st.b[KEY[i][0]].down || g_st.b[KEY[i][1]].down ? 1 : 0;
        if (i < 2 && v < 1) { v = fminf(1, hypotf(g_st.s[i].x, g_st.s[i].y)); if (v < 0.18f) v = 0; }
        int l = (int)lroundf(v * 16);
        rgb[i] = (unsigned)(0xFF * l / 16) << 16 | (unsigned)(0x46 * l / 16) << 8 | (unsigned)(0x20 * l / 16);
    }
    if (!memcmp(rgb, g_lit, sizeof(rgb)) && now_() - g_lit_from > 1500) return;   /* at first again and again: pocket-led is still turning them dark */
    memcpy(g_lit, rgb, sizeof(rgb));
    plat_leds_frame(rgb);
}

int check_tick(app_ctx_t *ctx, int visible) {
    (void)ctx;
    if (!g_open) return 0;
    if (!visible) { if (g_live) rest(); return 0; }
    if (!pad_test_active() && !g_live) {
        g_live = 1;   /* asked once a visit: without the pipe the page lives on actions */
        g_switch_known = 0;
        for (int i = 0; i < CK_N; ++i) g_st.b[i].down = g_st.b[i].stuck = 0;
        if (pad_test_open()) { memset(g_lit, 0, sizeof(g_lit)); leds_test(1); g_lit_from = now_(); }
    }
    pad_test_ev_t e;
    int go = -1;
    while (go < 0 && pad_test_next(&e)) {
        long now = now_();
        int id = ck_id(e.name);
        if (e.kind == '@') { g_skip += e.v[0]; ck_tick(&g_st, now_()); continue; }
        if (e.kind == 's') { stick(0, e.v[0], e.v[1], now); stick(1, e.v[2], e.v[3], now); if (g_st.s[0].quiet == now || g_st.s[1].quiet == now) idle_poke(); }
        else if (e.kind == 'w') { ck_switch(&g_st, e.v[0] == DEV_SIDE_UP, !g_switch_known, now); g_switch_known = 1; idle_poke(); }
        else if (id < 0) continue;
        else if (e.kind == 'd') { ck_press(&g_st, id, now); idle_poke(); }
        else if (e.kind == 'h') ck_held(&g_st, id, now);
        else if (e.kind == 'u' && ck_release(&g_st, id, now)) go = id;
    }
    g_more = ck_tick(&g_st, now_());
    if (go >= 0) { sfx_play(go == CK_X ? SFX_CONFIRM : SFX_BACK); shut(); return go == CK_X ? 2 : 1; }
    if (pad_test_active()) lights();
    return 0;
}

int check_on_action(app_ctx_t *ctx, input_action_t act) {
    static const struct { input_action_t act; int id; } T[] = {{ACT_UP, CK_UP}, {ACT_DOWN, CK_DOWN}, {ACT_LEFT, CK_LEFT}, {ACT_RIGHT, CK_RIGHT},
        {ACT_CONFIRM, CK_A}, {ACT_CTX, CK_X}, {ACT_SEC, CK_Y}, {ACT_L1, CK_L1}, {ACT_R1, CK_R1}, {ACT_L2, CK_L2}, {ACT_R2, CK_R2}, {ACT_SEARCH, CK_L3},
        {ACT_R3, CK_R3}, {ACT_SELECT, CK_SELECT}, {ACT_START, CK_START}, {ACT_QUICK, CK_MENU}, {ACT_F1, CK_F1}, {ACT_F2, CK_F2}};
    (void)ctx;
    if (act == ACT_BACK) { shut(); return 0; }
    for (size_t i = 0; i < sizeof(T) / sizeof(T[0]); ++i) if (T[i].act == act) { ck_press(&g_st, T[i].id, now_()); ck_release(&g_st, T[i].id, now_()); }
    g_more = 1;
    return 1;
}

void check_render(app_ctx_t *ctx, SDL_Renderer *r) {
    ck_draw(ctx, r, &g_st, now_());
    if (g_whole) g_whole = 0;
    else if (g_loading) g_loading = ck_draw_load_some(r);   /* once the page is seen: the tilted sticks, before anyone rolls one */
}

int check_damage(app_ctx_t *ctx, SDL_Rect *out) { (void)ctx; return g_open && !g_whole && !dev_snapshot_active() ? ck_draw_damage(&g_st, now_(), out) : 0; }

int check_frame_ms(void) { return g_open && (g_more || g_loading) ? 16 : 0; }
