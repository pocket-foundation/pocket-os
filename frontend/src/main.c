/* SPDX-License-Identifier: AGPL-3.0-only */
#include <SDL.h>
#include <fcntl.h>
#ifdef __linux__
#include <linux/input.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "core/app_icon.h"
#include "core/busy.h"
#include "core/draw.h"
#include "core/dots.h"
#include "core/motion.h"
#include "platform/fbdev.h"
#include "platform/platform.h"
#include "main_repeat.h"
#include "main_hud.h"
#include "core/font.h"
#include "core/later.h"
#include "core/launcher.h"
#include "core/sfx.h"
#include "core/sprite.h"
#include "core/sys_hw.h"
#include "core/trash.h"
#include "core/types.h"
#include "shell/shell.h"
#include "shell/boot_handover.h"
#include "domains/home/home_screen.h"
#include "domains/games/game_overlay_screen.h"
#include "domains/files/files_screen.h"
#include "domains/media/media_screen.h"
#include "domains/media/media_session.h"
#include "domains/ebook/ebook_screen.h"
#include "domains/search/search_screen.h"
#include "domains/photos/photos_screen.h"
#include "domains/settings/settings_screen.h"
#include "domains/settings/settings_net.h"
#include "dev_snapshot.h"
#include "main_idle.h"
#include "main_input.h"
#include "main_jack.h"
#include "main_exit.h"
#include "main_power.h"
#include "main_wait.h"
#include "core/wake.h"

static input_action_t map_key(SDL_Keycode k, Uint16 mod) {
    if (k == SDLK_q && (mod & KMOD_CTRL)) return ACT_QUIT;
    switch (k) {
        case SDLK_UP:           return ACT_UP;
        case SDLK_DOWN:         return ACT_DOWN;
        case SDLK_LEFT:         return ACT_LEFT;
        case SDLK_RIGHT:        return ACT_RIGHT;
        case SDLK_RETURN:
        case SDLK_z:            return ACT_CONFIRM;
        case SDLK_ESCAPE:
        case SDLK_x:
        case SDLK_BACKSPACE:    return ACT_BACK;
        case SDLK_c:            return ACT_CTX;
        case SDLK_v:            return ACT_SEC;
        case SDLK_q:            return ACT_L1;
        case SDLK_e:            return ACT_R1;
        case SDLK_LEFTBRACKET:  return ACT_L2;
        case SDLK_RIGHTBRACKET: return ACT_R2;
        case SDLK_TAB:          return ACT_SELECT;
        case SDLK_m:            return ACT_START;
        case SDLK_f:            return ACT_QUICK;
        case SDLK_SLASH:
        case SDLK_s:            return ACT_SEARCH;
        case SDLK_SPACE:        return ACT_PLAY_PAUSE;
        case SDLK_EQUALS:
        case SDLK_PLUS:         return ACT_VOL_UP;
        case SDLK_MINUS:        return ACT_VOL_DOWN;
        case SDLK_0:            return ACT_BRIGHT_UP;
        case SDLK_9:            return ACT_BRIGHT_DOWN;
        case SDLK_F1:           return ACT_F1;
        case SDLK_F2:           return ACT_F2;
        case SDLK_t:            return ACT_THEME;
        default:                return ACT_NONE;
    }
}

static input_action_t map_pad(Uint8 btn) {
    switch (btn) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP:       return ACT_UP;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:     return ACT_DOWN;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:     return ACT_LEFT;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:    return ACT_RIGHT;
        case SDL_CONTROLLER_BUTTON_A:             return ACT_CONFIRM;
        case SDL_CONTROLLER_BUTTON_B:             return ACT_BACK;
        case SDL_CONTROLLER_BUTTON_X:             return ACT_CTX;
        case SDL_CONTROLLER_BUTTON_Y:             return ACT_SEC;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:  return ACT_L1;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return ACT_R1;
        case SDL_CONTROLLER_BUTTON_LEFTSTICK:     return ACT_SEARCH;
        case SDL_CONTROLLER_BUTTON_RIGHTSTICK:    return ACT_R3;
        case SDL_CONTROLLER_BUTTON_BACK:          return ACT_SELECT;
        case SDL_CONTROLLER_BUTTON_START:         return ACT_START;
        case SDL_CONTROLLER_BUTTON_GUIDE:         return ACT_QUICK;
        default:                                  return ACT_NONE;
    }
}

static fbdev_t *g_fb;   /* the panel, when it is ours */
static uint32_t *front_page(int *pitch) { *pitch = g_fb->stride / 4; return fbdev_front(g_fb); }

int main(void) {
    main_exit_install();   /* before anything registers an exit handler */
    const char *snap = dev_snapshot_path();
    int use_fbdev = (!snap && !getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY") && access(PLAT_FB, R_OK | W_OK) == 0);
    fbdev_t fb;
    fb.fd = -1;
    if (use_fbdev && fbdev_open(&fb) == 0) {
        g_fb = &fb;
        busy_set_page(front_page);
        SDL_SetHint(SDL_HINT_VIDEODRIVER, "dummy");
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");   /* never GLES, even once SDL has "mali" */
    } else {
        use_fbdev = 0;
    }
    if (snap) SDL_SetHint(SDL_HINT_VIDEODRIVER, "dummy");

    Uint32 sdl_flags = snap ? SDL_INIT_VIDEO : (SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK);
    if (SDL_Init(sdl_flags) != 0) {
        fprintf(stderr, "SDL_Init error: %s\n", SDL_GetError());
        fbdev_close(&fb);
        return 1;
    }

    SDL_GameController *pad = NULL;
    SDL_Joystick *joy = NULL;
    SDL_JoystickID pocket_joy = -1;
    int pwr_fd = -1;
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        const char *nm = SDL_JoystickNameForIndex(i);
        /* The pocket-inputd uinput pad is always opened raw.  If SDL happens to
         * match it as a GameController, its generic a:b0 mapping would make the
         * physical B (BTN_SOUTH) report as A.  Keep it on our explicit table. */
        if (nm && strstr(nm, "PocketOS-Gamepad")) {
            joy = SDL_JoystickOpen(i);
            if (joy) pocket_joy = SDL_JoystickInstanceID(joy);
            fprintf(stderr, "[PocketOS] input: raw '%s' (%d buttons)\n", nm, joy ? SDL_JoystickNumButtons(joy) : 0);
        } else if (SDL_IsGameController(i) && !pad) {
            pad = SDL_GameControllerOpen(i);
            fprintf(stderr, "[PocketOS] input: controller '%s'\n", nm ? nm : "?");
        } else if (!joy) {
            joy = SDL_JoystickOpen(i);
            fprintf(stderr, "[PocketOS] input: raw joystick '%s'\n", nm ? nm : "?");
        }
    }

    SDL_Window *win = NULL;
    SDL_Surface *fb_surf = NULL;
    SDL_Renderer *r = NULL;
    if (use_fbdev || snap) {
        fb_surf = SDL_CreateRGBSurfaceWithFormat(0, SCREEN_W, SCREEN_H, 32, SDL_PIXELFORMAT_ARGB8888);
        r = fb_surf ? SDL_CreateSoftwareRenderer(fb_surf) : NULL;
    } else {
        win = SDL_CreateWindow(
            "PocketOS (" DEV_NAME ")",
            SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
            SCREEN_W, SCREEN_H, SDL_WINDOW_SHOWN
        );
        r = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (!r && win) r = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!r) {
        fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        if (pwr_fd >= 0) close(pwr_fd);
    if (pad) SDL_GameControllerClose(pad);
        if (joy) SDL_JoystickClose(joy);
        if (win) SDL_DestroyWindow(win);
        if (fb_surf) SDL_FreeSurface(fb_surf);
        fbdev_close(&fb);
        SDL_Quit();
        return 1;
    }
    font_ctx_t *font = font_init();
    if (!font) {
        fprintf(stderr, "font_init failed (no usable font found)\n");
        if (pwr_fd >= 0) close(pwr_fd);
    if (pad) SDL_GameControllerClose(pad);
        if (joy) SDL_JoystickClose(joy);
        SDL_DestroyRenderer(r);
        if (fb_surf) SDL_FreeSurface(fb_surf);
        if (win) SDL_DestroyWindow(win);
        fbdev_close(&fb);
        SDL_Quit();
        return 1;
    }
    app_ctx_t *shell = shell_create(font);
    if (snap) dev_snapshot_begin(shell);

    shell_register(shell, home_screen_vtable());
    game_overlay_register(shell, shell_register);   /* games wall + game art hub */
    shell_register(shell, files_screen_vtable());
    shell_register(shell, media_screen_vtable());
    shell_register(shell, ebook_screen_vtable());
    shell_register(shell, search_screen_vtable());
    shell_register(shell, settings_screen_vtable());
    settings_controls_start();
    shell_register(shell, photos_screen_vtable());

    fprintf(stderr, "[PocketOS] UI build %s %s | music socket %s | joysticks %d\n",
            __DATE__, __TIME__, music_sock_path(), SDL_NumJoysticks());
    pwr_fd = use_fbdev ? main_power_open() : -1;
    wake_init();   /* worker threads wake the idle wait (core/wake.h) */
    main_idle_init();   /* screen timeout + saved cpu profile */
    sfx_init();
    if (!snap && (use_fbdev || getenv("POCKETOS_BOOT_PIDFILE"))) boot_handover_begin();
    media_session_sync();
    trash_check();   /* deleted things older than 30 days */
    /* Back from a port (supervisor sets POCKET_RESUME=1): reopen Games; the games screen
     * restores tab + cursor from the resume file (core/launcher.h). */
    char resume_dom[16];
    if (launcher_resume_get("domain", resume_dom, sizeof(resume_dom)) == 0) {
        main_wait_pad_ok();   /* now: opening and closing the buttons takes 60 ms, four pictures of a game that goes on */
        if (strcmp(resume_dom, "games") == 0) shell_push(shell, DOMAIN_GAMES);
        else launcher_resume_done();
    }
    int running = 1;
    Uint32 last_sync = 0;
    int was_direct = 0;   /* last frame came from the gameplay fast path */
    int was_hud = 0;      /* ...with the OSD / a toast drawn on top */
    unsigned turn = 0;
    int bg_job = 0, dark = 0;
    Uint32 last_input = SDL_GetTicks();

    while (running) {
        /* While a game draws straight to the panel, all but its input can wait for every fourth picture. */
        int chores = !was_direct || !game_overlay_playing() || !(++turn & 3);
        if (chores) {
            main_power_poll(pwr_fd, shell);
            main_power_battery(shell);
            main_jack_poll(shell);      /* headphone jack + bluetooth audio route changes (main_jack.h) */
            bg_job = game_overlay_bg_tick(shell);   /* "get covers" child: drain its pipe even with the screen off */
        }
        if (snap) dev_snapshot_tick(shell);
        SDL_Event ev;
        /* Heat/battery: redrawing 1024x768 at 60 fps with nothing changing kept one
         * A53 core at 100 % and the CPU at 2 GHz. Full rate only while something
         * moves; otherwise sleep in poll() until input, a worker's wake (mpv frame,
         * cover, job result) or the per-state tick (main_wait.h). */
        int have = 0, woke = 1;
        if (use_fbdev && !snap) woke = main_wait(shell, pwr_fd, bg_job, last_input, &ev, &have);
        while (have || SDL_PollEvent(&ev)) {
            have = 0;
            woke = 1;
            if (ev.type == SDL_KEYDOWN || ev.type == SDL_CONTROLLERBUTTONDOWN ||
                ev.type == SDL_JOYBUTTONDOWN || ev.type == SDL_JOYHATMOTION) last_input = SDL_GetTicks();
            if (ev.type == SDL_QUIT) running = 0;
            else if (ev.type == SDL_KEYDOWN) {
                input_action_t act = map_key(ev.key.keysym.sym, ev.key.keysym.mod);
                if (act == ACT_QUIT) running = 0;
                else main_idle_dispatch(shell, act);
            } else if (ev.type == SDL_CONTROLLERBUTTONDOWN) {
                input_action_t a = map_pad(ev.cbutton.button);
                repeat_press(a);
                main_idle_dispatch(shell, a);
            } else if (ev.type == SDL_JOYBUTTONDOWN) {
                int ours = (pocket_joy >= 0) ? (ev.jbutton.which == pocket_joy) : !pad;
                if (ours) { input_action_t a = main_input_joy_btn(ev.jbutton.button); repeat_press(a); main_idle_dispatch(shell, a); }
            } else if (ev.type == SDL_JOYHATMOTION) {
                int ours = (pocket_joy >= 0) ? (ev.jhat.which == pocket_joy) : !pad;
                if (ours) {
                    input_action_t a = (ev.jhat.value & SDL_HAT_UP) ? ACT_UP : (ev.jhat.value & SDL_HAT_DOWN) ? ACT_DOWN
                                     : (ev.jhat.value & SDL_HAT_LEFT) ? ACT_LEFT : (ev.jhat.value & SDL_HAT_RIGHT) ? ACT_RIGHT : ACT_NONE;
                    if (a != ACT_NONE) { repeat_press(a); main_idle_dispatch(shell, a); }
                    else { repeat_release(); main_idle_release(); }
                }
            } else if (ev.type == SDL_JOYAXISMOTION || ev.type == SDL_CONTROLLERAXISMOTION) { main_input_axis(&ev, pocket_joy, pad != NULL);
            } else if (ev.type == SDL_KEYUP || ev.type == SDL_CONTROLLERBUTTONUP || ev.type == SDL_JOYBUTTONUP) {
                repeat_release();
                main_idle_release();
            }
        }
        if (pocket_joy >= 0) repeat_verify(joy);
        input_action_t rep = repeat_poll(SDL_GetTicks());
        if (rep != ACT_NONE) { woke = 1; last_input = SDL_GetTicks(); main_idle_dispatch(shell, rep); }

        if (launcher_exit_ready()) running = 0;   /* port handoff armed (toast fully in): exit to the supervisor */
        Uint32 now = SDL_GetTicks();
        if (now - last_sync > (use_fbdev && (game_overlay_playing() || (main_idle_off() && !media_session_now_playing())) ? 1500u : 400u)) {   /* screen off and silent, or a game: 1.5 s */
            media_session_sync();
            last_sync = now;
        }

        if (chores) dark = main_idle_frame(shell, use_fbdev);   /* screen off: no render, no blit */
        /* Timed-out idle tick and nothing on Home changed: keep the frame on the panel. */
        int same = use_fbdev && !snap && main_wait_skip(shell, woke, dark);
        if (same) shell_frame_ticks(shell);
        int fw = fb.w < SCREEN_W ? fb.w : SCREEN_W, fh = fb.h < SCREEN_H ? fb.h : SCREEN_H;
        int hud = use_fbdev && main_hud_prepare(shell, r, fb_surf, fw, fh, !dark && was_direct);
        /* Gameplay fast path: the frame goes straight into the hidden framebuffer
         * page, which is then panned to at the vblank (fbdev.c "Buffer protocol").
         * The wait for the last pan comes before the core runs, so input is read
         * as late as possible: shown at the next vblank. */
        int direct = 0;
        if (!dark && !same && use_fbdev && game_overlay_direct_ok(shell)) {
            if (!was_direct || (was_hud && !hud)) fbdev_direct_reset();   /* wipe a gone HUD */
            int stale = 1;
            game_overlay_direct_ready(shell, r);
            int gpu = game_overlay_direct_gpu(fw, fh);
            void *page = fbdev_direct_begin(&fb, fh, &stale, gpu || game_overlay_direct_later());
            long off = gpu && page ? (long)((Uint8 *)page - (Uint8 *)fb.mem) : -1;
            int rc = page ? game_overlay_direct_frame(shell, page, off, fb.stride, fw, fh, stale, hud) : 0;
            if (rc >= 2) {
                if (hud) main_hud_copy(fb_surf, page, fb.stride, fw, fh);
                int vw = 0, vh = 0;
                game_overlay_direct_view(&vw, &vh);
                fbdev_direct_present(rc == 3, vw, vh, game_overlay_direct_wait, game_overlay_direct_fence());
            }
            direct = rc > 0;
        }
        if (was_direct && !direct) game_overlay_direct_left();
        was_hud = direct && hud;
        was_direct = direct;
        int ho = BOOT_HO_NONE;   /* boot animation hand-over: HOLD = pocket-boot owns the panel */
        if (!direct && !same && (!dark || !use_fbdev)) {   /* desktop keeps drawing the black veil */
            ho = boot_handover_frame(shell, r);
            if (ho == BOOT_HO_NONE) {
                shell_render(shell, r);
                main_idle_overlay(r);   /* desktop preview of dim / off */
            }
            SDL_RenderPresent(r);
        }
        sfx_tick(game_overlay_running() || (media_session_video_active() && media_session_now_playing()));
        if (use_fbdev) {
            if (!dark && !same) {
                int dn = 0;
                const SDL_Rect *dmg = ho == BOOT_HO_NONE ? shell_frame_damage(&dn) : NULL;
                if (!direct && ho != BOOT_HO_HOLD) fbdev_blit_dirty(&fb, fb_surf, dmg, dn);   /* drawn rects */
                else if (!direct) fbdev_invalidate();
            }
            main_idle_backlight();   /* after the blit: a wake never lights a stale frame */
            /* ~60 fps cap: sleep only what is left of the frame (a fixed 16 ms
             * on top of render + blit halved game speed on the handheld). */
            Uint32 spent = SDL_GetTicks() - now, frame = (Uint32)main_wait_frame_ms();
            if (spent < frame && (woke || !dark)) SDL_Delay(frame - spent);   /* a dark tick goes straight back to sleep */
        } else if (snap) {
            if (dev_snapshot_capture(fb_surf)) running = 0;
            SDL_Delay(16);
        }
    }

    if (pwr_fd >= 0) close(pwr_fd);
    if (pad) SDL_GameControllerClose(pad);
    if (joy) SDL_JoystickClose(joy);
    if (launcher_exit_code() && use_fbdev) shell_port_give(shell, r, fb_surf);
    game_overlay_shutdown();
    later_flush();            /* a volume step whose settings file has not followed yet */
    photos_shutdown();        /* decoder thread + textures, before the renderer goes */
    sfx_shutdown();
    shell_destroy(shell);
    font_quit(font);          /* frees the glyph cache textures */
    sprite_shutdown();
    app_icon_shutdown();      /* Home's app pictures */
    draw_shutdown(); dots_shutdown();
    SDL_DestroyRenderer(r);
    if (fb_surf) SDL_FreeSurface(fb_surf);
    if (win) SDL_DestroyWindow(win);
    fbdev_close(&fb);
    SDL_Quit();
    return snap ? dev_snapshot_finish() : launcher_exit_code();
}
