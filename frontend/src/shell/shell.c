/* SPDX-License-Identifier: AGPL-3.0-only */
#include "shell/shell_priv.h"
#include "domains/games/game_overlay_screen.h"
#include "core/still.h"
#include "core/fsx.h"
#include "core/motion.h"
#include "core/ui.h"
#include "core/kb.h"
#include "domains/media/media_session.h"
#include "domains/ebook/ebook_screen.h"
#include "domains/settings/settings_net.h"
#include "domains/settings/settings_usb.h"
#include "domains/settings/settings_screen.h"
#include "core/art_job.h"
#include "core/logo.h"
#include "core/clock.h"
#include "core/prefs.h"   /* + core/sys_hw.h */
#include "core/draw.h"
#include "core/fun.h"
#include "core/sfx.h"
#include "core/webd_client.h"
#include "core/net_power.h"
#include "core/prof.h"
#include "core/port_levels.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static void prefs_now(const app_ctx_t *ctx, sys_prefs_t *p) {
    const audio_mixer_t *mx = media_mixer_get();
    /* Live brightness: Settings sets it through sys_hw directly, so the
     * shell's copy may be stale; never write the stale value back. */
    int b = sys_hw_get_brightness();
    *p = *prefs_get();   /* settings.conf holds more than the shell owns; a reload would end incognito */
    p->theme_idx = ctx->theme_idx; p->brightness = b > 0 ? b : ctx->brightness;
    p->master_vol = mx->master_vol; p->game_vol = mx->game_vol; p->music_vol = mx->music_vol;
}
void shell_save_prefs(const app_ctx_t *ctx) { sys_prefs_t p; prefs_now(ctx, &p); sys_hw_prefs_save(&p); }
void shell_save_levels(const app_ctx_t *ctx) { sys_prefs_t p; prefs_now(ctx, &p); sys_hw_prefs_save_levels(&p); }

app_ctx_t *shell_create(font_ctx_t *font) {
    app_ctx_t *ctx = calloc(1, sizeof(*ctx));
    if (!ctx) return NULL;
    ctx->font = font;
    ctx->current = DOMAIN_HOME;
    sys_prefs_t p;
    sys_hw_prefs_load(&p);
    if (port_levels_take(&p)) sys_hw_prefs_save(&p);   /* changed while a port ran */
    ctx->theme_idx = 1;
    ctx->brightness = p.brightness;
    sys_hw_set_brightness(ctx->brightness);
    media_mixer_set_max_vol(100 + 25 * p.vol_boost);   /* settings > sound > louder than 100 */
    int dv = p.master_vol - media_mixer_get()->master_vol;
    if (dv != 0) media_mixer_adjust(0, dv);
    if (p.game_vol != media_mixer_get()->game_vol) media_mixer_adjust(2, p.game_vol - media_mixer_get()->game_vol);
    if (p.music_vol != media_mixer_get()->music_vol) media_mixer_adjust(1, p.music_vol - media_mixer_get()->music_vol);
    sys_hw_set_volume(media_mixer_get()->master_vol);
    sfx_set_level(p.ui_sounds);
    clock_init();   /* TZ from settings.conf (exported to children: RetroArch, ports) */
    return ctx;
}

domain_id_t shell_current(const app_ctx_t *ctx) { return ctx ? ctx->current : DOMAIN_HOME; }

void shell_destroy(app_ctx_t *ctx) {   /* before font_quit / SDL_DestroyRenderer (main.c) */
    ebook_save(); settings_sys_shutdown(); lock_music_shutdown(); media_card_shutdown(); lock_wall_shutdown(); shell_wall_shutdown(); media_session_shutdown(); logo_shutdown(); free(ctx);
}

void shell_register(app_ctx_t *ctx, const screen_vtable_t *vt) {
    if (ctx && vt && vt->id < DOMAIN_COUNT) ctx->screens[vt->id] = vt;
}

const theme_t *app_theme(const app_ctx_t *ctx)         { return ui_console() ? theme_console(ctx->theme_idx) : &THEMES[ctx->theme_idx]; }
font_ctx_t    *app_font(const app_ctx_t *ctx)          { return ctx->font; }
void           app_cycle_theme(app_ctx_t *ctx)         { ctx->theme_idx = 1; shell_save_prefs(ctx); }
int            shell_has_return(const app_ctx_t *ctx)  { return ctx && ctx->sp > 0; }
domain_id_t    shell_return_target(const app_ctx_t *c) { return (c && c->sp > 0) ? c->stack[c->sp - 1] : DOMAIN_HOME; }
const char    *shell_return_name(const app_ctx_t *c) {
    if (!c || c->sp <= 0) return "Home";
    domain_id_t t = c->stack[c->sp - 1];
    return (t < DOMAIN_COUNT && c->screens[t] && c->screens[t]->name) ? c->screens[t]->name : "Home";
}
int            shell_is_fullscreen(const app_ctx_t *c) { return c->fullscreen; }
void           shell_set_fullscreen(app_ctx_t *c, int fs) { if (c) c->fullscreen = fs ? 1 : 0; }

void shell_toast(app_ctx_t *ctx, const char *msg, int is_error) {
    if (!ctx || !msg) return;
    if (!notify_filter(ctx, msg, is_error)) return;   /* do not disturb (shell_notify.c) */
    char up[256];
    if (is_error && msg[0] >= 'a' && msg[0] <= 'z') {   /* reasons that come from a system tool */
        str_copy(up, sizeof(up), msg);
        up[0] = (char)(up[0] - 32);
        msg = up;
    }
    toast_show(&ctx->toast, msg, is_error);
    sfx_play(is_error ? SFX_ERROR : SFX_NOTIFY);
}

void shell_goto(app_ctx_t *ctx, domain_id_t target) {
    if (!ctx || target >= DOMAIN_COUNT || !ctx->screens[target]) return;
    domain_id_t prev = ctx->current;
    ctx->current = target;
    ctx->sp = 0;
    ctx->fullscreen = 0;
    ctx->quick_open = 0;
    if (ctx->screens[target]->on_enter) ctx->screens[target]->on_enter(ctx, prev);
}

void shell_push(app_ctx_t *ctx, domain_id_t target) {
    if (!ctx || target >= DOMAIN_COUNT || !ctx->screens[target]) return;
    domain_id_t prev = ctx->current;
    if (prev != target) {
        if (ctx->sp >= SHELL_STACK_MAX) {
            memmove(&ctx->stack[0], &ctx->stack[1], (SHELL_STACK_MAX - 1) * sizeof(domain_id_t));
            ctx->sp = SHELL_STACK_MAX - 1;
        }
        ctx->stack[ctx->sp++] = prev;
    }
    ctx->current = target;
    ctx->fullscreen = 0;
    ctx->quick_open = 0;
    if (ctx->screens[target]->on_enter) ctx->screens[target]->on_enter(ctx, prev);
}

void shell_push_music(app_ctx_t *ctx) {
    if (!ctx) return;
    if (media_session_video_active()) media_session_set_tab(MEDIA_TAB_VIDEO);
    else if (media_session_status()->title[0]) media_session_set_tab(MEDIA_TAB_MUSIC);
    media_session_set_from_browse(0);
    media_session_set_browse(0);
    shell_push(ctx, DOMAIN_MEDIA);
}

void shell_back(app_ctx_t *ctx) {
    if (!ctx) return;
    sfx_play(SFX_BACK);
    if (ctx->sp > 0) {
        domain_id_t from = ctx->current;
        ctx->current = ctx->stack[--ctx->sp];
        ctx->fullscreen = 0;
        ctx->quick_open = 0;
        const screen_vtable_t *vt = ctx->screens[ctx->current];
        if (vt && vt->on_return) vt->on_return(ctx, from);
        return;
    }
    if (ctx->current != DOMAIN_HOME) shell_goto(ctx, DOMAIN_HOME);
}

void shell_do_sleep(app_ctx_t *ctx) {
    if (media_session_video_active() && media_session_now_playing()) media_video_toggle();
    if (media_session_status()->playing) media_session_cmd("PAUSE");
    ebook_save(); net_power_before_sleep();   /* companion browsers: "PocketOS is asleep" */
    art_job_before_sleep();     /* game art stops before wi-fi goes down; resumes after wake */
    if (sys_hw_sleep() != 0) shell_toast(ctx, "Sleep works on the handheld only", 0);
    art_job_after_wake();
    shell_incognito_after_wake(ctx);
}

static void handle_quick_action(app_ctx_t *ctx, input_action_t act) {
    if (act == ACT_BACK && cc_back(ctx)) return;   /* out of notifications / the music list first */
    if (act == ACT_BACK || act == ACT_QUICK) { ctx->quick_open = 0; cc_close_anim(); return; }
    cc_action(ctx, act);
}

static void dispatch_inner(app_ctx_t *ctx, input_action_t act);

/* Game / music channel changed by this key (pause menu, audio mix, settings):
 * remember it at once (user decision: the levels persist). */
void shell_dispatch(app_ctx_t *ctx, input_action_t act) {
    const audio_mixer_t *mx = media_mixer_get();
    int g = mx->game_vol, m = mx->music_vol;
    dispatch_inner(ctx, act);
    if (ctx && (mx->game_vol != g || mx->music_vol != m)) shell_save_prefs(ctx);
}

static void dispatch_inner(app_ctx_t *ctx, input_action_t act) {
    if (!ctx || act == ACT_NONE) return;
    fun_enter_drop();   /* input during a staggered entry: draw the screen live again */
    if (act != ACT_SLEEP) ctx->last_input_ms = SDL_GetTicks();
    if (keys_filter(ctx, act)) return;   /* side switch "lock buttons": only power passes */

    /* Hardware Master Volume & Brightness work everywhere */
    if (act == ACT_VOL_UP || act == ACT_VOL_DOWN) {
        const char *why = cc_volume_step(ctx, act == ACT_VOL_UP ? +5 : -5);
        const audio_mixer_t *mx = media_mixer_get();
        if (!ctx->quick_open || why) osd_show_volume(&ctx->osd, mx->master_vol, mx->max_vol, why);
        return;
    }
    if (act == ACT_BRIGHT_UP || act == ACT_BRIGHT_DOWN) {
        int b = sys_hw_get_brightness() + (act == ACT_BRIGHT_UP ? +10 : -10);
        ctx->brightness = b < 10 ? 10 : (b > 100 ? 100 : b);
        sys_hw_set_brightness(ctx->brightness);
        shell_save_levels(ctx);
        if (!ctx->quick_open) osd_show_brightness(&ctx->osd, ctx->brightness);
        return;
    }
    if (act == ACT_SLEEP)      { shell_power_key(ctx); return; }   /* lock and screen off */
    if (act == ACT_POWER_LONG) { pmenu_show(ctx); return; }      /* power held: sleep / restart / power off */
    if (shell_sleep_pending()) return;                            /* lock frame going out, then suspend */
    if (pmenu_open())          { pmenu_action(ctx, act); return; }   /* over any screen, the lock screen too */
    if (shell_music_key(ctx, act)) return;   /* play / pause, previous, next: everywhere, locked too (shell_music.c) */
    if (lock_active())         { lock_dispatch(ctx, act); return; }   /* pocket protection */
    if (lock_setup_open())     { lock_setup_action(ctx, act); return; }
    if (act == ACT_HOME || act == ACT_HOME_LONG) { if (!switcher_open() || act == ACT_HOME_LONG) keys_home(ctx, act); else switcher_action(ctx, act); return; }
    if (switcher_open())       { switcher_action(ctx, act); return; }   /* app switcher (HOME held) */
    if (act == ACT_THEME)      { app_cycle_theme(ctx); return; }
    if (act == ACT_SCREENSHOT) { shot_request(ctx); return; }

    /* UI sounds (core/sfx.h): queued now, started after this frame's render. */
    if (act == ACT_UP || act == ACT_DOWN || act == ACT_LEFT || act == ACT_RIGHT) sfx_play(SFX_NAVIGATE);
    else if (act == ACT_CONFIRM) sfx_play(SFX_CONFIRM);
    else if (act == ACT_BACK) sfx_play(SFX_BACK);
    fun_press(act);   /* console v5: confirm pop, toggle bounce arming */

    if (ctx->quick_open) { handle_quick_action(ctx, act); return; }
    if (clock_prompt_open()) { clock_prompt_action(ctx, act); return; }   /* modal over Home */

    const screen_vtable_t *vt = ctx->screens[ctx->current];
    int in_modal = (vt && vt->modal_open && vt->modal_open(ctx));
    if (!in_modal) {
        if (act == ACT_QUICK) { cc_open(ctx); return; }
        if (act == ACT_SELECT) {
            if (ctx->current == DOMAIN_MEDIA && !media_session_browse()) shell_back(ctx);
            else { int lib = ctx->current == DOMAIN_MEDIA; shell_push_music(ctx); if (lib) media_session_set_from_browse(1); }   /* B: back to the library */
            return;
        }
        if (act == ACT_START && ctx->current != DOMAIN_SEARCH) {   /* Search: START submits */
            if (ctx->current == DOMAIN_SETTINGS) shell_back(ctx);
            else shell_push(ctx, DOMAIN_SETTINGS);
            return;
        }
        if (act == ACT_SEARCH) {
            if (ctx->current == DOMAIN_SEARCH) shell_back(ctx);
            else shell_push(ctx, DOMAIN_SEARCH);
            return;
        }
    }

    if (vt && vt->on_action) vt->on_action(ctx, act);
    /* A modal that closed itself on MENU passes it on (network panels, §4.5). */
    if (in_modal && act == ACT_QUICK && ctx->current == DOMAIN_SETTINGS && !(vt->modal_open && vt->modal_open(ctx))) cc_open(ctx);
}

void shell_prof_begin(app_ctx_t *ctx);   /* shell_prof.c: dev frame profiler */
void shell_prof_end(void);
static void render_frame(app_ctx_t *ctx, SDL_Renderer *r);

void shell_render(app_ctx_t *ctx, SDL_Renderer *r) {
    shell_prof_begin(ctx);
    still_frame(r);   /* the frame before this one, for an effect that starts from it */
    shell_damage_reset();
    kb_plate_reset();
    render_frame(ctx, r);
    shell_prof_end();
}

/* Everything drawn over the screen and its bands. */
static void render_overlays(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    shell_render_quick_sheet(ctx, r);   /* open, or sliding closed */
    clock_prompt_render(ctx, r);
    lock_setup_render(ctx, r);
    switcher_render(ctx, r);
    pmenu_render(ctx, r);
    shot_frame(ctx, r);   /* screenshot: this frame, before the OSD and toasts */

    int show_osd = (!ctx->quick_open || ctx->osd.note) && osd_is_active(&ctx->osd);   /* the Control Center has its own bar */
    if (show_osd) osd_render(&ctx->osd, r, ctx->font, th, toast_is_active(&ctx->toast));
    toast_render(&ctx->toast, r, ctx->font, th, show_osd);
}

void shell_frame_ticks(app_ctx_t *ctx) {
    webd_frame();   /* worker polls only while the companion is on or a companion UI is open */
    settings_net_tick(ctx); settings_usb_tick(ctx);   /* network jobs/polling/toasts; usb debugging state (never blocks) */
    if (webd_take_new_pairs() > 0) shell_toast(ctx, "New browser connected", 0);
    settings_time_tick(ctx);   /* clock set / sync results */
    first_boot_frame(ctx);    /* setup wizard (before the clock prompt it replaces), update result, low space */
    clock_prompt_frame(ctx);
}

static void render_frame(app_ctx_t *ctx, SDL_Renderer *r) {
    if (shell_power_pending()) { shell_power_render(ctx, r); return; }
    const theme_t *th = app_theme(ctx);
    shell_frame_ticks(ctx);
    if (lock_active()) {   /* full screen; only critical toasts and feedback on top */
        /* Unchanged and nothing on top, on a surface that keeps its pixels: skip. */
        int busy = shell_hud_active(ctx) || pmenu_open() || shell_sleep_pending() || shot_busy() || lock_animating() ||
                   SDL_RenderGetWindow(r) != NULL;
        if (lock_frame_same(ctx, r, busy)) { shell_damage_none(); return; }
        lock_render(ctx, r);
        shell_sleep_frame();   /* sleep: this frame is what wakes up */
        int saved = ctx->theme_idx;
        ctx->theme_idx = lock_theme_idx(ctx);   /* the dialog, OSD and toasts in the lock's dark palette */
        const theme_t *lth = app_theme(ctx);
        pmenu_render(ctx, r);
        shot_frame(ctx, r);   /* a capture asked for just before locking: take what is shown */
        int lock_osd = osd_is_active(&ctx->osd);
        if (lock_osd) osd_render(&ctx->osd, r, ctx->font, lth, toast_is_active(&ctx->toast));
        toast_render(&ctx->toast, r, ctx->font, lth, lock_osd);
        ctx->theme_idx = saved;
        return;
    }
    const screen_vtable_t *vt = ctx->screens[ctx->current];
    /* Screen push / pop (core/motion.h): the new screen slides in 24 px from the
     * side it comes from and fades up from the case colour. Pop slides back the
     * other way. Bands stay put. Off when a game or fullscreen video draws. */
    static int last_dom = -1, last_sp = 0;
    static motion_t push_mo;
    static int push_dir = 1;
    if ((int)ctx->current != last_dom) {
        fun_cancel();   /* a confirm pop never lands on the new screen */
        if (last_dom >= 0 && !ctx->fullscreen) {
            push_dir = ctx->sp >= last_sp ? 1 : -1;
            fun_enter_start();   /* console, motion on: staggered entry instead of the slide */
            if (!fun_enter_active()) { motion_set(&push_mo, 0.0f); motion_to(&push_mo, 1.0f, MO_PUSH); }
        }
        last_dom = (int)ctx->current;
    }
    last_sp = ctx->sp;
    float pp = ctx->fullscreen ? 1.0f : motion_progress(&push_mo);
    int top = ctx->fullscreen ? 0 : TOPBAR_H, bot = ctx->fullscreen ? SCREEN_H : SCREEN_H - HINTBAR_H;
    int edy = ctx->fullscreen ? 0 : fun_enter_dy();
    /* Only a rect of the screen changes (a focus move in Home's tile row):
     * redraw just that on the retained frame (shell_partial.c). */
    if (shell_partial_frame(ctx, r, pp < 1.0f || fun_enter_active())) return;
    /* Control Center at rest: the veiled screen beneath is a cached copy (cc_draw.c). */
    if (cc_backdrop_draw(ctx, r)) {
        kb_focus_suppress_reset();
        kb_focus_suppress(1);
        if (!ctx->fullscreen) shell_repaint_hintbar(ctx, r);
        prof_mark("bars");
        kb_focus_suppress_reset();
        render_overlays(ctx, r);
        return;
    }

    /* An entry composed from a still paints every row (bands + still): no clear. */
    int still = !ctx->fullscreen && fun_enter_wants_still((int)ctx->current);
    if (!still) {
        SDL_SetRenderDrawColor(r, th->bg.r, th->bg.g, th->bg.b, 255);
        SDL_RenderClear(r);
        if (ui_console() && !ctx->fullscreen) shell_render_wallpaper(ctx, r, ctx->current != DOMAIN_HOME);
        prof_mark("clear");
    }

    /* Under the Control Center the screen keeps drawing but shows no focus. */
    kb_focus_suppress_reset();
    if (ctx->quick_open || clock_prompt_open() || lock_setup_open() || switcher_open() || pmenu_open()) kb_focus_suppress(1);
    if (!ctx->fullscreen) shell_render_topbar(ctx, r);
    prof_mark("topbar");
    if (still) {
        /* Staggered entry: the screen is drawn into a still (once, when it says
         * its frame is static) and each entry frame is composed from it. */
        if (!fun_enter_have_still()) {   /* first entry frame (or after input): draw it, keep it */
            /* Paint backdrop first: frame still holds previous screen */
            if (ui_console()) shell_render_wallpaper(ctx, r, ctx->current != DOMAIN_HOME);
            else draw_rect(r, 0, top, SCREEN_W, bot - top, th->bg);
            if (vt && vt->render) vt->render(ctx, r);
            fun_enter_capture(r, top, bot);
        }
        prof_mark("screen");
        fun_enter_compose(r, th, edy, top, bot);
        prof_mark("veil");
    } else {
        if (pp < 1.0f) {
            SDL_Rect vp = {(int)(push_dir * motion_dx(MO_PUSH_DX) * (1.0f - pp)), 0, SCREEN_W, SCREEN_H};
            SDL_RenderSetViewport(r, &vp);
        }
        if (edy) { SDL_Rect vp = {0, edy, SCREEN_W, SCREEN_H}; SDL_RenderSetViewport(r, &vp); }
        if (vt && vt->render) vt->render(ctx, r);
        if (edy) SDL_RenderSetViewport(r, NULL);
        prof_mark("screen");
        if (!ctx->fullscreen) fun_enter_veil(r, th, top, bot);
        prof_mark("veil");
    }
    if (pp < 1.0f) {
        SDL_RenderSetViewport(r, NULL);
        SDL_Color c = th->bg;
        c.a = (Uint8)(200.0f * (1.0f - pp));
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        draw_rect(r, 0, top, SCREEN_W, bot - top, c);
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    }
    if ((pp < 1.0f || (edy && !still) || ui_console()) && !ctx->fullscreen)
        shell_render_topbar(ctx, r);   /* band over the sliding screen or full-bleed wallpaper */
    if (!ctx->fullscreen) shell_render_hintbar(ctx, r);
    prof_mark("bars");
    kb_focus_suppress_reset();
    game_overlay_page(ctx, r);
    render_overlays(ctx, r);
}

int shell_overlay_modal(const app_ctx_t *ctx) {
    return shell_power_pending() || shell_sleep_pending() || pmenu_open() || ctx->quick_open || switcher_open() || keys_animating() || lock_animating() || shot_busy();
}

int shell_overlay_visible(const app_ctx_t *ctx) { return shell_overlay_modal(ctx) || shell_hud_active(ctx); }
