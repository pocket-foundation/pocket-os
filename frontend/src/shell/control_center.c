/* SPDX-License-Identifier: AGPL-3.0-only */
/* Control Center (MENU), layout and input: docs/ux/03-system-flows-and-states.md
 * §2. Two columns, the same in both interfaces: what you can change on the
 * left (volume, brightness, four switches, settings), what plays on the right
 * (the media card, the same one in the same place as in the in-game menu).
 * The D-pad visits the left column only. Media is run by its own buttons from
 * everywhere in the panel: L1 previous, X play / pause, R1 next, L2 / R2 how
 * loud, Y the music list, which opens in the left column. SELECT opens the
 * player, START the focused item's own page. Drawing: cc_draw.c. */
#include "shell/shell_dots.h"
#include "domains/settings/settings_screen.h"
#include "domains/media/media_session.h"
#include "domains/settings/settings_net.h"
#include "core/prefs.h"
#include "core/sys_hw.h"
#include "core/ui.h"

#define ROWS 5
static const signed char k_grid[ROWS][2] = {
    {CC_VOL, CC_VOL}, {CC_BRIGHT, CC_BRIGHT}, {CC_WIFI, CC_BT}, {CC_DND, CC_TIMER}, {CC_SETTINGS, CC_ART},
};
static int g_col;    /* the column Up / Down keep across the full-width rows */
static int g_list;   /* the music list (Y) has the left column */

int cc_list_open(void) { return g_list; }
void cc_list_close(void) { if (g_list) media_quick_close(); g_list = 0; }

/* One layout, two sets of sizes. */
typedef struct { int pad, head, gap, mid, rw, bar, foot; } lay_t;
static lay_t lay(void) {
    if (!ui_console()) return (lay_t){22, 62, 10, 18, 404, 64, 64};
    return (lay_t){22, 70, 12, 18, 448, 72, 72};
}

SDL_Rect cc_panel_rect(void) {
    if (ui_dots()) return (SDL_Rect){0, 0, SCREEN_W, DK_BOT};   /* a page */
    if (ui_console()) return (SDL_Rect){36, 84, SCREEN_W - 72, ui_content_bot() - 8 - 84};
    return (SDL_Rect){CC_PX, CC_PY, CC_PW, CC_PH};
}

SDL_Rect cc_col_rect(int right) {
    if (ui_dots()) return right ? (SDL_Rect){646, 6, 372, 692} : (SDL_Rect){6, 6, 628, 692};
    lay_t L = lay();
    SDL_Rect p = cc_panel_rect();
    int y = p.y + L.head, h = p.h - L.head - L.pad;
    if (right) return (SDL_Rect){p.x + p.w - L.pad - L.rw, y, L.rw, h};
    return (SDL_Rect){p.x + L.pad, y, p.w - 2 * L.pad - L.mid - L.rw, h};
}

SDL_Rect cc_rect(int it) {
    if (ui_dots()) return cc_dots_rect(it);
    lay_t L = lay();
    SDL_Rect c = cc_col_rect(0);
    int half = (c.w - L.gap) / 2, tile = (c.h - 2 * L.bar - L.foot - 4 * L.gap) / 2, ty = c.y + 2 * (L.bar + L.gap);
    int fy = c.y + c.h - L.foot, art = shell_art_cc_visible(), rx = c.x + c.w - half;
    switch (it) {
    case CC_VOL:      return (SDL_Rect){c.x, c.y, c.w, L.bar};
    case CC_BRIGHT:   return (SDL_Rect){c.x, c.y + L.bar + L.gap, c.w, L.bar};
    case CC_WIFI:     return (SDL_Rect){c.x, ty, half, tile};
    case CC_BT:       return (SDL_Rect){rx, ty, half, tile};
    case CC_DND:      return (SDL_Rect){c.x, fy - L.gap - tile, half, tile};
    case CC_MODE: case CC_TIMER: return (SDL_Rect){rx, fy - L.gap - tile, half, tile};
    case CC_SETTINGS: return (SDL_Rect){c.x, fy, art ? half : c.w, L.foot};
    case CC_ART:      return (SDL_Rect){rx, fy, art ? half : 0, L.foot};
    default:          return (SDL_Rect){0, 0, 0, 0};
    }
}

void cc_open(app_ctx_t *ctx) {
    ctx->quick_open = 1;
    ctx->quick_sel = CC_VOL;
    ctx->notif_open = 0;
    cc_list_close();
    g_col = 0;
    settings_net_refresh_async();
    cc_open_anim();   /* now, so the first frame already reads the screen as shown (cc_backdrop.c) */
}

/* Up / Down walk the rows, wrap and keep the column; Left / Right step inside a row of two. */
static void move_focus(app_ctx_t *ctx, int dr, int dc) {
    if (ui_dots()) { ctx->quick_sel = cc_dots_move(ctx->quick_sel, dr, dc); return; }
    int row = 0;
    for (int r = 0; r < ROWS; ++r) for (int c = 0; c < 2; ++c)
        if (k_grid[r][c] == ctx->quick_sel) {
            row = r;
            if (k_grid[r][0] != k_grid[r][1] && (r < ROWS - 1 || shell_art_cc_visible())) g_col = c;
        }
    if (dc) g_col = dc > 0;
    row = (row + dr + ROWS) % ROWS;
    int it = k_grid[row][g_col];
    ctx->quick_sel = it == CC_ART && !shell_art_cc_visible() ? CC_SETTINGS : it;
}

/* Mute (A on the volume) is the side switch's "silent": the speaker goes quiet, the volume is
 * kept and headphones / bluetooth still play; the top bar shows the mute glyph. */
static void toggle_mute(app_ctx_t *ctx) {
    (void)ctx;
    sys_hw_set_speaker_mute(!sys_hw_speaker_muted());
}

const char *cc_volume_step(app_ctx_t *ctx, int delta) {
    const char *why = NULL;
    if (sys_hw_speaker_muted()) {
        /* The switch wins (user decision 2026-12-27): the level moves, the speaker stays silent, and
         * the user is told why. Headphones and bluetooth are heard anyway: nothing to say. */
        if (!keys_switch_mutes()) sys_hw_set_speaker_mute(0);   /* muted with A: a step unmutes */
        else if (sys_hw_speaker_out()) why = keys_muted_note();
    }
    media_mixer_adjust(0, delta);
    sys_hw_set_volume(media_mixer_get()->master_vol);
    shell_save_levels(ctx);
    return why;
}

static void toggle_radio(app_ctx_t *ctx, int is_wifi) {
    if (!settings_net_available()) { shell_toast(ctx, "Only available on the handheld", 0); return; }
    settings_net_radio_toggle(is_wifi);   /* worker thread; the tile shows a pending state */
}

/* The same switch as Settings, Look, Mode. */
static void toggle_mode(void) {
    sys_prefs_t p = *prefs_get();
    p.ui_light = !p.ui_light;
    sys_hw_prefs_save(&p);
}

static void activate(app_ctx_t *ctx, int it) {
    switch (it) {
    case CC_VOL:      toggle_mute(ctx); break;
    case CC_WIFI:     toggle_radio(ctx, 1); break;
    case CC_BT:       toggle_radio(ctx, 0); break;
    case CC_DND:      notify_toggle_dnd(ctx); break;
    case CC_TIMER:    sleep_timer_cycle(ctx); break;
    case CC_SETTINGS:
        ctx->quick_open = 0;
        if (ctx->current != DOMAIN_SETTINGS) shell_push(ctx, DOMAIN_SETTINGS);
        break;
    case CC_ART:      shell_art_cc_activate(ctx); break;
    case CC_MODE:     toggle_mode(); break;
    default: break;
    }
}

const char *cc_hint(const app_ctx_t *ctx) {
    if (ctx->notif_open) return notify_hint();
    if (g_list) return media_quick_hint();
    switch (ctx->quick_sel) {   /* the media buttons are on the card, not repeated here */
    case CC_VOL:    return sys_hw_speaker_muted() ? "[</>] Volume  [A] Unmute  [SELECT] Player  [B] Close"
                                                  : "[</>] Volume  [A] Mute  [SELECT] Player  [B] Close";
    case CC_BRIGHT: return "[</>] Brightness  [SELECT] Player  [B] Close";
    case CC_WIFI: case CC_BT:   /* START opens the radio's panel; nothing to open without the hardware */
        if (!settings_net_available()) return "[SELECT] Player  [B] Close";
        return ctx->quick_sel == CC_WIFI ? "[A] On / Off  [START] Networks  [B] Close" : "[A] On / Off  [START] Devices  [B] Close";
    case CC_DND:      return "[A] On / Off  [START] Notifications  [B] Close";
    case CC_TIMER:    return "[A] Change  [SELECT] Player  [B] Close";
    case CC_ART:      return "[A] Pause / Resume  [B] Close";
    default:          return "[A] Open  [SELECT] Player  [B] Close";
    }
}

static void open_player(app_ctx_t *ctx) { cc_list_close(); ctx->quick_open = 0; shell_push_music(ctx); }

/* The media card's buttons and Y, from every item and inside the music list. 1 = handled. */
static int music_action(app_ctx_t *ctx, input_action_t act) {
    int m = media_card_action(ctx, act);
    if (m == 1 || (m == 2 && g_list)) return 1;
    if (m != 2 && (act != ACT_SEC || g_list)) return 0;
    media_quick_open();
    g_list = media_quick_active();
    return 1;
}

int cc_back(app_ctx_t *ctx) {
    if (ctx->notif_open) { ctx->notif_open = 0; return 1; }
    if (!g_list) return 0;
    if (media_quick_on_action(ctx, ACT_BACK)) g_list = 0;
    return 1;
}

/* START: the focused item's own page in Settings (Settings itself for the others). */
static void open_page(app_ctx_t *ctx, int sel) {
    if (sel == CC_DND) { ctx->notif_open = 1; ctx->notif_sel = 0; return; }
    ctx->quick_open = 0;
    if (ctx->current != DOMAIN_SETTINGS) shell_push(ctx, DOMAIN_SETTINGS);
    if (sel == CC_WIFI && settings_net_available()) settings_open_wifi(ctx);
    else if (sel == CC_BT && settings_net_available()) settings_open_bt(ctx);
}

void cc_action(app_ctx_t *ctx, input_action_t act) {
    if (ctx->notif_open) { notify_action(ctx, act); return; }
    if (act == ACT_SELECT) { open_player(ctx); return; }
    if (music_action(ctx, act)) return;
    if (g_list) {
        if (media_quick_on_action(ctx, act)) g_list = 0;
        return;
    }
    int sel = ctx->quick_sel;
    if (act == ACT_UP || act == ACT_DOWN) {
        move_focus(ctx, act == ACT_UP ? -1 : 1, 0);
        return;
    }
    if (act == ACT_LEFT || act == ACT_RIGHT) {
        int dir = act == ACT_RIGHT ? 1 : -1;
        if (sel == CC_VOL) {
            const char *why = cc_volume_step(ctx, dir * 5);
            if (why) osd_show_volume(&ctx->osd, media_mixer_get()->master_vol, media_mixer_get()->max_vol, why);
        } else if (sel == CC_BRIGHT) {
            int b = sys_hw_get_brightness() + dir * 10;
            ctx->brightness = b < 10 ? 10 : (b > 100 ? 100 : b);
            sys_hw_set_brightness(ctx->brightness);
            shell_save_prefs(ctx);
        } else {
            move_focus(ctx, 0, dir);
        }
        return;
    }
    if (act == ACT_CONFIRM) { activate(ctx, sel); return; }
    if (act == ACT_START) open_page(ctx, sel);
}
