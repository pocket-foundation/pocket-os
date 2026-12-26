/* SPDX-License-Identifier: AGPL-3.0-only */
/* Screenshots (REQ §4.4): Control Center tile or the "screenshot" hotkey.
 *
 * Capture never re-renders: the shell reads back the frame it just drew
 * (SDL_RenderReadPixels on the software renderer = the fbdev source surface),
 * before the OSD and toasts are drawn on top. A loaded game (playing on the
 * direct fb path, or paused under its drawer) is captured from the core's own
 * frame instead (retroarch_peek_frame, native resolution). PNG encoding and
 * the write run on a detached worker thread; the result comes back as a toast.
 *
 * Files: <files root>/screenshots/<yyyymmdd-hhmmss>.png (/mnt/SD1 on the
 * handheld); shot-NNNN.png while the clock is unset. POCKETOS_SCREENSHOT_DIR
 * overrides the folder (tests). */
#define _POSIX_C_SOURCE 200809L
#include "shell/shell_priv.h"
#include "core/clock.h"
#include "core/png_write.h"
#include "domains/games/game_overlay_screen.h"
#include "domains/games/retroarch.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { SHOT_IDLE = 0, SHOT_RUNNING, SHOT_OK, SHOT_FAIL };

typedef struct { uint8_t *rgb; int w, h; char path[1024]; } shot_job_t;

static int        g_pending;     /* capture at the end of the next shell_render */
static SDL_atomic_t g_state;     /* SHOT_* */

int shot_busy(void) { return g_pending || SDL_AtomicGet(&g_state) == SHOT_RUNNING; }

static void shot_dir(char *out, size_t cap) {
    const char *o = getenv("POCKETOS_SCREENSHOT_DIR");
    if (o && o[0]) { snprintf(out, cap, "%s", o); return; }
    const char *root = getenv("POCKET_FILES_ROOT");
    snprintf(out, cap, "%s/screenshots", root && root[0] ? root : "/mnt/SD1");
}

static int make_path(char *out, size_t cap) {
    char dir[900];
    shot_dir(dir, sizeof(dir));
    if (mkdir(dir, 0755) != 0 && errno != EEXIST) return -1;
    char stem[32];
    if (clock_valid()) {
        struct tm tmv;
        clock_local(&tmv);
        strftime(stem, sizeof(stem), "%Y%m%d-%H%M%S", &tmv);
        snprintf(out, cap, "%s/%s.png", dir, stem);
        for (int i = 2; access(out, F_OK) == 0 && i < 100; ++i) snprintf(out, cap, "%s/%s-%d.png", dir, stem, i);
        return access(out, F_OK) == 0 ? -1 : 0;
    }
    for (int i = 1; i < 10000; ++i) {   /* clock unset: next free counter */
        snprintf(out, cap, "%s/shot-%04d.png", dir, i);
        if (access(out, F_OK) != 0) return 0;
    }
    return -1;
}

static int worker(void *arg) {
    shot_job_t *j = arg;
    int rc = png_write_rgb(j->path, j->rgb, j->w, j->h, 3);
    if (rc != 0) fprintf(stderr, "[PocketOS] screenshot: writing %s failed\n", j->path);
    else fprintf(stderr, "[PocketOS] screenshot: %s (%dx%d)\n", j->path, j->w, j->h);
    free(j->rgb);
    free(j);
    SDL_AtomicSet(&g_state, rc == 0 ? SHOT_OK : SHOT_FAIL);
    return 0;
}

/* Takes ownership of rgb. */
static void start(app_ctx_t *ctx, uint8_t *rgb, int w, int h) {
    shot_job_t *j = calloc(1, sizeof(*j));
    if (!j || make_path(j->path, sizeof(j->path)) != 0) {
        free(rgb); free(j);
        shell_toast(ctx, "Screenshot not saved: storage not writable", 1);
        return;
    }
    j->rgb = rgb; j->w = w; j->h = h;
    SDL_AtomicSet(&g_state, SHOT_RUNNING);
    SDL_Thread *t = SDL_CreateThread(worker, "screenshot", j);
    if (t) SDL_DetachThread(t);
    else worker(j);   /* no thread: encode inline once */
}

static int capture_game(app_ctx_t *ctx) {
    unsigned w = 0, h = 0;
    float ar = 0;
    const uint32_t *px = game_overlay_running() ? retroarch_peek_frame(&w, &h, &ar) : NULL;
    if (!px || w == 0 || h == 0 || w > 4096 || h > 4096) return 0;
    uint8_t *rgb = malloc((size_t)w * h * 3);
    if (!rgb) return 0;
    for (size_t i = 0, n = (size_t)w * h; i < n; ++i) {   /* 0xFFRRGGBB */
        rgb[i * 3] = (uint8_t)(px[i] >> 16); rgb[i * 3 + 1] = (uint8_t)(px[i] >> 8); rgb[i * 3 + 2] = (uint8_t)px[i];
    }
    start(ctx, rgb, (int)w, (int)h);
    return 1;
}

void shot_request(app_ctx_t *ctx) {
    if (shot_busy()) { shell_toast(ctx, "Still saving the last screenshot", 0); return; }
    if (capture_game(ctx)) return;
    g_pending = 1;
}

void shot_frame(app_ctx_t *ctx, SDL_Renderer *r) {
    if (!g_pending) return;
    g_pending = 0;
    int w = 0, h = 0;
    if (SDL_GetRendererOutputSize(r, &w, &h) != 0 || w <= 0 || h <= 0) { w = SCREEN_W; h = SCREEN_H; }
    uint8_t *rgb = malloc((size_t)w * h * 3);
    if (!rgb || SDL_RenderReadPixels(r, NULL, SDL_PIXELFORMAT_RGB24, rgb, w * 3) != 0) {
        free(rgb);
        shell_toast(ctx, "Screenshot failed", 1);
        return;
    }
    start(ctx, rgb, w, h);
}

void shot_tick(app_ctx_t *ctx) {
    int st = SDL_AtomicGet(&g_state);
    if (st != SHOT_OK && st != SHOT_FAIL) return;
    SDL_AtomicSet(&g_state, SHOT_IDLE);
    ctx->last_input_ms = SDL_GetTicks();   /* feedback to the capture press, even under do not disturb */
    shell_toast(ctx, st == SHOT_OK ? "Screenshot saved" : "Screenshot failed", st != SHOT_OK);
}
