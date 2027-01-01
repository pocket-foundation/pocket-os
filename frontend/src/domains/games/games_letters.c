/* SPDX-License-Identifier: AGPL-3.0-only */
/* Letter strip and the L2 / R2 letter steps (games_letters.h). */
#include "domains/games/games_letters.h"
#include "core/dev_mode.h"
#include "core/hold.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/ui.h"
#include "core/wake.h"

#define SHOW_MS 1200
#define HOLD_MS 380
#define STEP_MS 110
#define BUCKETS 28          /* # a..z, and a second # for what sorts after z */
#define BTN_L2  6           /* pocket-inputd pad (main_input.c) */
#define BTN_R2  7

static Uint32   g_last, g_next;     /* last step (0 = strip hidden), next step of a hold */
static int      g_dir, g_cur;       /* g_dir: the held direction, 0 = none */
static unsigned g_have, g_rel;      /* bit per bucket with games; hold_releases() at the press */

/* The bucket a title sorts into: the same byte order as the list (strcasecmp). */
int games_letters_bucket(const wall_ref_t *ref) {
    const game_rom_t *rom = &games_lib_roms(ref->con, NULL)[ref->idx];
    if (games_is_portmaster(rom->path)) return 0;   /* pinned first */
    unsigned char c = (unsigned char)rom->title[0];
    if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + 32);
    return c < 'a' ? 0 : c > 'z' ? 27 : c - 'a' + 1;
}

static int first_of(const wall_ref_t *refs, int n, int b) {
    for (int i = 0; i < n; ++i) if (games_letters_bucket(&refs[i]) == b) return i;
    return 0;
}

static int step(const wall_ref_t *refs, int n, int sel, int dir, int wrap) {
    int b = games_letters_bucket(&refs[sel]);
    if (dir < 0 && first_of(refs, n, b) != sel) return first_of(refs, n, b);
    for (int k = 1; k < BUCKETS; ++k) {
        int t = b + dir * k;
        if (t < 0 || t >= BUCKETS) {
            if (!wrap) return sel;
            t = (t + BUCKETS) % BUCKETS;
        }
        if (g_have >> t & 1) return first_of(refs, n, t);
    }
    return sel;
}

static void stepped(const wall_ref_t *ref) {
    Uint32 now = SDL_GetTicks();
    g_last = now ? now : 1;
    g_cur = games_letters_bucket(ref);
}

/* One redraw when the strip is due to leave (the main loop may sleep by then). */
static void arm_end(void) { SDL_AddTimer(SHOW_MS + 20, wake_timer, NULL); }

int games_letters_press(const wall_ref_t *refs, int n, int sel, input_action_t act) {
    int dir = act == ACT_R2 ? 1 : -1;
    if (n <= 0 || sel < 0 || sel >= n) return sel;
    if (g_dir == dir && g_rel == hold_releases() && !dev_snapshot_active()) return sel;   /* a keyboard's own repeat */
    g_have = 0;
    for (int i = 0; i < n; ++i) g_have |= 1u << games_letters_bucket(&refs[i]);
    sel = step(refs, n, sel, dir, 1);
    stepped(&refs[sel]);
    g_dir = dev_snapshot_active() ? 0 : dir;
    g_rel = hold_releases();
    g_next = g_last + HOLD_MS;
    arm_end();
    return sel;
}

int games_letters_tick(const wall_ref_t *refs, int n, int sel) {
    if (!g_dir) return sel;
    int down = hold_pad_button(g_dir > 0 ? BTN_R2 : BTN_L2);
    if (down < 0) down = g_rel == hold_releases();
    if (!down || n <= 0 || sel < 0 || sel >= n) { g_dir = 0; arm_end(); return sel; }
    motion_poke();   /* frames keep coming while the key is down */
    if ((Sint32)(SDL_GetTicks() - g_next) < 0) return sel;
    g_next = SDL_GetTicks() + STEP_MS;
    sel = step(refs, n, sel, g_dir, 0);
    stepped(&refs[sel]);
    return sel;
}

int games_letters_shown(void) {
    if (g_last && SDL_GetTicks() - g_last > SHOW_MS) g_last = 0;
    return g_last != 0;
}

void games_letters_hide(void) { g_last = 0; g_dir = 0; }

void games_letters_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int w, int cy) {
    int con = ui_console(), n = g_have >> 27 & 1 ? 28 : 27, px = con ? 22 : 18, disc = con ? 44 : 34;
    SDL_Color face = con ? th->inv_fill : th->text, ink = con ? th->inv_fg : th->bg, none = th->text;
    none.a = 82;   /* 32 %: no game starts with it */
    for (int i = 0; i < n; ++i) {
        char s[2] = {i == 0 || i == 27 ? '#' : (char)('a' + i - 1), 0};
        int cx = x + (int)((i + 0.5f) * (float)w / (float)n);
        if (i == g_cur) draw_disc(r, cx, cy, disc, face);
        font_draw_center(f, r, s, cx, kb_ty(cy, px), px, i == g_cur ? FONT_BOLD : FONT_SEMIBOLD,
                         i == g_cur ? ink : g_have >> i & 1 ? th->text : none);
    }
}
