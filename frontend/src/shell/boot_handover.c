/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "shell/boot_handover.h"
#include "shell/shell_priv.h"
#include "core/logo.h"
#include "core/types.h"
#include "core/ui.h"

#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#define HO_WAIT_MS  1500u  /* exit part 1 needs <= 400 + 360 ms; then pocket-boot is told to go */
#define X2_MS       520.0

enum { ST_OFF = 0, ST_PRERENDER, ST_WAIT, ST_FLY };
static int          g_state, g_pid, g_frames;
static Uint32       g_t0;
static SDL_Texture *g_home;
static double       g_draw_ms, g_draw_max;

/* 1 while `pid` is a live (non-zombie) pocket-boot. */
static int boot_alive(int pid) {
    char path[64], buf[128];
    snprintf(path, sizeof(path), "/proc/%d/stat", pid);
    FILE *fp = fopen(path, "r");
    if (!fp) return 0;
    size_t n = fread(buf, 1, sizeof(buf) - 1, fp);
    fclose(fp);
    buf[n] = '\0';
    const char *rp = strrchr(buf, ')');
    return strstr(buf, "(pocket-boot)") != NULL && rp && rp[1] == ' ' && rp[2] != 'Z';
}

int boot_handover_begin(void) {
    const char *pf = getenv("POCKETOS_BOOT_PIDFILE");
    FILE *fp = fopen(pf && pf[0] ? pf : "/run/pocket-boot.pid", "r");
    int pid = 0;
    if (fp) {
        if (fscanf(fp, "%d", &pid) != 1) pid = 0;
        fclose(fp);
    }
    if (pid <= 1 || !boot_alive(pid)) return 0;
    g_pid = pid;
    g_state = ST_PRERENDER;
    return 1;
}

int boot_handover_active(void) { return g_state != ST_OFF; }

/* cubic-bezier(x1, y1, x2, y2) at x (8 Newton steps, as in the spec's mock). */
static double bez(double x1, double y1, double x2, double y2, double x) {
    if (x <= 0) return 0;
    if (x >= 1) return 1;
    double cx = 3 * x1, bx = 3 * (x2 - x1) - cx, ax = 1 - cx - bx;
    double cy = 3 * y1, by = 3 * (y2 - y1) - cy, ay = 1 - cy - by, t = x;
    for (int i = 0; i < 8; ++i) {
        double f = ((ax * t + bx) * t + cx) * t - x, d = (3 * ax * t + 2 * bx) * t + cx;
        if (fabs(f) < 1e-5 || d == 0) break;
        t -= f / d;
    }
    return ((ay * t + by) * t + cy) * t;
}
static double seg(double t, double a, double b) { return t <= a ? 0 : t >= b ? 1 : (t - a) / (b - a); }
static const theme_t *onyx(void) {
    for (int i = 0; i < THEME_COUNT; ++i)
        if (THEMES[i].name && strcmp(THEMES[i].name, "Onyx") == 0) return &THEMES[i];
    return &THEMES[0];
}

static void finish(void) {
    if (g_home) SDL_DestroyTexture(g_home);
    g_home = NULL;
    g_state = ST_OFF;
    if (g_frames)
        fprintf(stderr, "[PocketOS] boot hand-over: %d frames, draw avg %.1f ms, max %.1f ms\n",
                g_frames, g_draw_ms / g_frames, g_draw_max);
}

static int prerender(app_ctx_t *ctx, SDL_Renderer *r) {
    g_home = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, SCREEN_W, SCREEN_H);
    if (g_home && SDL_SetRenderTarget(r, g_home) == 0) {
        ctx->hide_brand = 1;
        shell_render(ctx, r);
        ctx->hide_brand = 0;
        SDL_SetRenderTarget(r, NULL);
        SDL_SetTextureBlendMode(g_home, SDL_BLENDMODE_BLEND);
    } else if (g_home) {
        SDL_DestroyTexture(g_home);
        g_home = NULL;
    }
    kill((pid_t)g_pid, SIGUSR1);   /* pocket-boot: start exit part 1 */
    g_t0 = SDL_GetTicks();
    g_state = ST_WAIT;
    return BOOT_HO_HOLD;
}

/* Exit part 2: the mark flies from its boot-plate spot (scripts/make-bootlogo.py:
 * dark mark PLATE_H px tall, centred, top at PLATE_Y) to the top bar while Home
 * fades in; the dark mark cross-fades to the theme's variant on the way. */
#define PLATE_Y 262
#define PLATE_H 172
static void fly(app_ctx_t *ctx, SDL_Renderer *r, double f) {
    const theme_t *o = onyx(), *u = app_theme(ctx);
    double p = bez(.5, 0, .1, 1, seg(f, 0, X2_MS - 40)), py = bez(.3, 0, .1, 1, seg(f, 0, X2_MS - 40));
    double h = bez(0, 0, .2, 1, seg(f, 60, 400)), brand = bez(.4, 0, .2, 1, seg(f, 340, X2_MS));
    SDL_SetRenderDrawColor(r, o->bg.r, o->bg.g, o->bg.b, 255);
    SDL_RenderClear(r);
    if (g_home && h > 0) {
        SDL_SetTextureAlphaMod(g_home, (Uint8)lround(h * 255));
        SDL_RenderCopy(r, g_home, NULL, NULL);
    }
    SDL_Rect mk, wd;
    shell_brand_geom(&mk, &wd);
    int pw = logo_width(LOGO_MARK, PLATE_H), px = (SCREEN_W - pw) / 2;
    SDL_Rect d = {(int)lround(px + (mk.x - px) * p), (int)lround(PLATE_Y + (mk.y - PLATE_Y) * py),
                  (int)lround(pw + (mk.w - pw) * p), (int)lround(PLATE_H + (mk.h - PLATE_H) * p)};
    logo_draw_scaled(r, LOGO_MARK, 1, PLATE_H, &d, 255);
    if (!logo_is_dark(u)) logo_draw_scaled(r, LOGO_MARK, 0, PLATE_H, &d, (Uint8)lround(h * 255));
    if (brand > 0) pocket_wordmark_draw(ctx->font, r, u, wd.x, wd.y, wd.h, (Uint8)lround(brand * 255));
}

int boot_handover_frame(app_ctx_t *ctx, SDL_Renderer *r) {
    switch (g_state) {
    case ST_PRERENDER:
        return prerender(ctx, r);
    case ST_WAIT:
        if (boot_alive(g_pid)) {
            if (SDL_GetTicks() - g_t0 < HO_WAIT_MS) return BOOT_HO_HOLD;
            kill((pid_t)g_pid, SIGTERM);   /* stuck: it exits at once, without drawing */
        }
        g_state = ST_FLY;
        g_t0 = SDL_GetTicks();
        /* fall through */
    case ST_FLY: {
        double f = (double)(SDL_GetTicks() - g_t0);
        if (f >= X2_MS) { finish(); return BOOT_HO_NONE; }
        Uint64 c0 = SDL_GetPerformanceCounter();
        fly(ctx, r, f);
        SDL_RenderFlush(r);   /* time the real raster work, not the command batch */
        double ms = (double)(SDL_GetPerformanceCounter() - c0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
        g_draw_ms += ms;
        if (ms > g_draw_max) g_draw_max = ms;
        ++g_frames;
        return BOOT_HO_DRAWN;
    }
    default:
        return BOOT_HO_NONE;
    }
}
