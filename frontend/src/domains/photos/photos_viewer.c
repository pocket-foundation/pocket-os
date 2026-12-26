/* SPDX-License-Identifier: AGPL-3.0-only */
/* Photo viewer: state, controls, slideshow clock and the view composition.
 * The picture on screen is one 1024x768 streaming texture, re-composed only
 * when the view changes (picture, zoom, pan, turn); a static picture costs
 * one unscaled copy per frame and nothing reaches the panel (dirty tiles).
 * Controls (user decision D2, 2026-12-13): L1 / R1 step photos, L2 / R2 zoom
 * out / in and so do D-pad Down / Up (user decision, never pan); Left / Right
 * always step photos. The left stick pans (frames run only while it is
 * deflected and the picture is zoomed). X turns, A shows the info panel,
 * Y the options (slideshow and its interval, info, lock wallpaper: a picture
 * on the card goes to the crop editor in shell/lock_wall.c, as Files' "lock
 * wallpaper" does).
 * Rotation and zoom are done here in one pass (bilinear below 2x, nearest
 * above), never by SDL_RenderCopyEx in the software renderer. */
#include "domains/photos/photos_priv.h"
#include "core/recents.h"
#include "core/idle.h"
#include "core/stick.h"
#include "core/types.h"
#include "core/wallpaper.h"
#include "core/wake.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int      phv_open, phv_idx = -1, phv_info, phv_zoom, phv_rot, phv_slide, phv_dir = 1, phv_direct;
ph_pic_t phv_cur = {.idx = -1}, phv_next = {.idx = -1};
Uint32   phv_hint_until;
Uint32   phv_pos_until;
int      phv_sheet, phv_sheet_sel;

static const double ZOOM[] = {1.0, 1.5, 2.0, 3.0, 4.0};
#define NZOOM ((int)(sizeof(ZOOM) / sizeof(ZOOM[0])))
#define CANVAS 0xFF0E0F11u

static SDL_Texture *g_view;
static int          g_dirty = 1;
static double       g_fx = 0.5, g_fy = 0.5;   /* view centre, fraction of the turned picture */
static Uint32       g_slide_at;
static SDL_TimerID  g_timer;

void phv_mark_dirty(void) { g_dirty = 1; }

void phv_pic_free(ph_pic_t *p) {
    free(p->px);
    memset(p, 0, sizeof(*p));
    p->idx = -1;
}

static int loaded(void) { return phv_cur.idx == phv_idx && phv_cur.gen == ph_gen && phv_cur.px; }

/* ---- slideshow clock: a one-shot SDL timer wakes the sleeping main loop ---- */
/* ms 0: the slideshow interval. */
static void arm_slide_ms(Uint32 ms) {
    if (g_timer) { SDL_RemoveTimer(g_timer); g_timer = 0; }
    if (!phv_slide) return;
    if (!ms) ms = (Uint32)(ph_slide_s > 0 ? ph_slide_s : 5) * 1000u;
    g_slide_at = SDL_GetTicks() + ms;
    g_timer = SDL_AddTimer(ms, wake_timer, NULL);
}
static void arm_slide(void) { arm_slide_ms(0); }

static void stop_slide(void) { phv_slide = 0; arm_slide(); }

static void reset_view(void) { phv_zoom = 0; phv_rot = 0; g_fx = g_fy = 0.5; g_dirty = 1; }

static int step(app_ctx_t *ctx, int dir) {
    int n = ph_next_photo(phv_idx, dir);
    if (n < 0) { if (!phv_slide) shell_toast(ctx, dir > 0 ? "Last photo" : "First photo", 0); return 0; }
    phv_dir = dir;
    phv_idx = n;
    ph_sel = n;
    phv_pos_until = SDL_GetTicks() + 2500;   /* position chip: "4 / 20" */
    int z = phv_zoom;   /* zoom carries over to the next photo; pan re-centres, turn resets */
    reset_view();
    phv_zoom = z;
    return 1;
}

static void slide_toast(app_ctx_t *ctx) {
    char m[48];
    snprintf(m, sizeof(m), "Slideshow: a photo every %d s", ph_slide_s);
    shell_toast(ctx, m, 0);
}

void phv_enter(app_ctx_t *ctx, int idx, int slideshow) {
    phv_open = 1;
    phv_idx = idx;
    phv_dir = 1;
    phv_info = 0;
    phv_sheet = 0;
    reset_view();
    phv_slide = slideshow && ph_photo_count() > 1;
    arm_slide();
    phv_hint_until = SDL_GetTicks() + 3000;
    phv_pos_until = SDL_GetTicks() + 2500;
    shell_set_fullscreen(ctx, 1);
    char path[PH_MAX_P];   /* recent activity: the photo opened, not every step or slide (not a server's: its copy is temporary) */
    if (!phv_slide && !ph_remote && !ph_from_files && !ph_trash && idx >= 0 && idx < ph_count && !ph_entries[idx].is_dir && ph_entry_path(idx, path, sizeof(path)) == 0)
        recents_add(REC_PHOTO, ph_entries[idx].name, ph_folder_label(), path);
    if (slideshow && !phv_slide) shell_toast(ctx, "A slideshow needs two photos", 0);
    else if (phv_slide) slide_toast(ctx);
}

void phv_leave(app_ctx_t *ctx) {
    stop_slide();
    if (phv_idx >= 0 && phv_idx < ph_count) ph_sel = phv_idx;   /* back in the grid on the last photo viewed (it scrolls into view) */
    phv_open = 0;
    phv_sheet = 0;
    phv_pic_free(&phv_cur);   /* hand the ~25 MB back as soon as the grid is up */
    phv_pic_free(&phv_next);
    if (g_view) { SDL_DestroyTexture(g_view); g_view = NULL; }
    shell_set_fullscreen(ctx, 0);
}

/* Left stick pan, time based: PAN_PX screen px per second at full deflection.
 * Only read while zoomed, so a fitted picture never asks for frames. */
#define PAN_PX 1200.0
static Uint32 g_pan_at;

static int g_panning;   /* stick moving: compose with nearest sampling (bilinear is too slow per frame) */

/* Turned picture size and the screen scale at the current zoom. */
static double view_scale(int *rw, int *rh) {
    *rw = (phv_rot & 1) ? phv_cur.h : phv_cur.w;
    *rh = (phv_rot & 1) ? phv_cur.w : phv_cur.h;
    double s = (double)SCREEN_W / *rw;
    if ((double)SCREEN_H / *rh < s) s = (double)SCREEN_H / *rh;
    return s * ZOOM[phv_zoom];
}

static void stick_pan(void) {
    float x, y;
    if (phv_zoom <= 0 || !loaded() || !stick_left(&x, &y)) {
        g_pan_at = 0;
        if (g_panning) { g_panning = 0; g_dirty = 1; }   /* stick released: one smooth frame */
        return;
    }
    g_panning = 1;
    Uint32 now = SDL_GetTicks();
    double dt = g_pan_at ? (now - g_pan_at) / 1000.0 : 1.0 / 60.0;
    if (dt > 0.05) dt = 0.05;   /* a stalled frame never jumps the picture */
    g_pan_at = now;
    int rw, rh;
    double s = view_scale(&rw, &rh);
    g_fx += x * PAN_PX * dt / (s * rw);
    g_fy += y * PAN_PX * dt / (s * rh);
    g_dirty = 1;
    phv_hint_until = 0;
    idle_poke();   /* panning is use: the screen stays on */
}

void phv_tick(app_ctx_t *ctx) {
    if (!phv_open) return;
    stick_pan();
    if (!phv_slide) return;
    if (SDL_TICKS_PASSED(SDL_GetTicks() + 30, g_slide_at)) {
        /* still decoding: look again shortly (a timer, or the sleeping main loop never wakes for it) */
        static int late;   /* the picture came after its turn: give it a full interval once it shows */
        if (phv_cur.idx != phv_idx || phv_cur.gen != ph_gen) { late = 1; arm_slide_ms(250); return; }
        if (late) { late = 0; arm_slide(); return; }
        if (!step(ctx, +1)) { stop_slide(); shell_toast(ctx, "End of the slideshow", 0); return; }
        arm_slide();
    }
}

static void zoom_by(int d) {
    int z = phv_zoom + d;
    if (z < 0 || z >= NZOOM) return;
    phv_zoom = z;
    if (z == 0) g_fx = g_fy = 0.5;   /* back to fit: re-centre */
    g_dirty = 1;
}

/* A server's picture is only a temporary copy: it must be copied to the card first. */
int phv_wall_ok(void) {
    return !ph_remote && !ph_trash && phv_idx >= 0 && phv_idx < ph_count && !ph_entries[phv_idx].is_dir;
}

static void close_viewer(app_ctx_t *ctx) {
    int direct = phv_direct;
    phv_direct = 0;
    phv_leave(ctx);
    if (direct && shell_has_return(ctx)) shell_back(ctx);
}

/* The list was read again without the photo on screen: its place holds the next one. */
void phv_gone(app_ctx_t *ctx) {
    int n = phv_idx < ph_count && !ph_entries[phv_idx].is_dir ? phv_idx : ph_next_photo(phv_idx < ph_count ? phv_idx : ph_count, -1);
    if (n < 0) { phv_idx = -1; close_viewer(ctx); return; }
    phv_idx = ph_sel = n;
    phv_pos_until = SDL_GetTicks() + 2500;
    reset_view();
}

void phv_slide_start(app_ctx_t *ctx) {
    phv_slide = ph_photo_count() > 1;
    arm_slide();
    if (phv_slide) slide_toast(ctx); else shell_toast(ctx, "A slideshow needs two photos", 0);
}

/* Viewer options (Y): start slideshow / every n s, show or hide info / lock
 * wallpaper, move to trash; in the trash its own two (photos_trash.c). The D-pad moves, A chooses, B or Y close. */
static void sheet_action(app_ctx_t *ctx, input_action_t act) {
    if (ph_trash) { if (pht_sheet_action(ctx, act, phv_idx, 2, &phv_sheet, &phv_sheet_sel)) phv_gone(ctx); return; }
    if (act == ACT_BACK || act == ACT_SEC) { phv_sheet = 0; return; }
    if (act != ACT_CONFIRM) { phv_sheet_sel = ph_sheet_move(phv_sheet_sel, act, ph_remote ? 4 : 5); return; }
    if (phv_sheet_sel == 4) { phv_sheet = 0; if (pht_delete(ctx, phv_idx) == 0) phv_gone(ctx); return; }
    if (phv_sheet_sel == 0) { phv_sheet = 0; phv_info = 0; phv_slide_start(ctx); return; }
    if (phv_sheet_sel == 1) { ph_slide_next_interval(); return; }
    if (phv_sheet_sel == 2) { phv_info = !phv_info; phv_sheet = 0; return; }
    char path[PH_MAX_P];
    if (!phv_wall_ok() || ph_entry_path(phv_idx, path, sizeof(path)) != 0) {
        shell_toast(ctx, "Copy it to the card first", 1);
        return;
    }
    phv_sheet = 0;
    wall_edit_request(WALL_CUSTOM, path, 0);   /* the crop editor opens over the viewer */
}

void phv_action(app_ctx_t *ctx, input_action_t act) {
    phv_hint_until = 0;
    if (phv_sheet) { sheet_action(ctx, act); return; }
    if (act == ACT_BACK) {
        if (phv_slide) { stop_slide(); shell_toast(ctx, "Slideshow stopped", 0); return; }
        close_viewer(ctx);
        return;
    }
    int have = loaded();   /* loading or can't show: nothing to zoom or turn */
    switch (act) {
    case ACT_CONFIRM: phv_info = !phv_info; break;
    case ACT_SEC:   /* options; a running slideshow stops first */
        if (phv_slide) stop_slide();
        phv_sheet = 1; phv_sheet_sel = 0;
        break;
    case ACT_CTX: if (have) { phv_rot = (phv_rot + 1) & 3; g_fx = g_fy = 0.5; g_dirty = 1; } break;
    case ACT_R2: case ACT_UP: if (have) zoom_by(+1); break;
    case ACT_L2: case ACT_DOWN: if (have) zoom_by(-1); break;
    case ACT_LEFT: case ACT_RIGHT:   /* always the previous / next photo (zoomed: left stick pans) */
    case ACT_L1: case ACT_R1: {
        int d = (act == ACT_RIGHT || act == ACT_R1) ? 1 : -1;
        if (step(ctx, d)) arm_slide();
        break;
    }
    default: break;
    }
}

int phv_zoom_pct(void) {
    if (!loaded() || phv_cur.ow <= 0) return 0;
    int rw = (phv_rot & 1) ? phv_cur.h : phv_cur.w, rh = (phv_rot & 1) ? phv_cur.w : phv_cur.h;
    double s = (double)SCREEN_W / rw;
    if ((double)SCREEN_H / rh < s) s = (double)SCREEN_H / rh;
    return (int)(s * ZOOM[phv_zoom] * phv_cur.w / phv_cur.ow * 100.0 + 0.5);
}

/* Two-channel-at-a-time lerp of packed ARGB, weight a in 0..256. */
static uint32_t lerp(uint32_t p, uint32_t q, unsigned a) {
    uint32_t rb = ((p & 0x00FF00FFu) * (256 - a) + (q & 0x00FF00FFu) * a) >> 8;
    uint32_t g  = (((p >> 8) & 0x00FF00FFu) * (256 - a) + ((q >> 8) & 0x00FF00FFu) * a) >> 8;
    return (rb & 0x00FF00FFu) | ((g & 0x00FF00FFu) << 8);
}

static void compose(uint32_t *dst, int pitch) {
    const ph_pic_t *p = &phv_cur;
    int w = p->w, h = p->h, q = phv_rot & 3;
    int rw = (q & 1) ? h : w, rh = (q & 1) ? w : h;
    double s = (double)SCREEN_W / rw;
    if ((double)SCREEN_H / rh < s) s = (double)SCREEN_H / rh;
    s *= ZOOM[phv_zoom];
    double hw = SCREEN_W / (2.0 * s), hh = SCREEN_H / (2.0 * s);   /* half view, picture px */
    double cx = g_fx * rw, cy = g_fy * rh;
    if (rw * s <= SCREEN_W) cx = rw / 2.0; else { if (cx < hw) cx = hw; if (cx > rw - hw) cx = rw - hw; }
    if (rh * s <= SCREEN_H) cy = rh / 2.0; else { if (cy < hh) cy = hh; if (cy > rh - hh) cy = rh - hh; }
    g_fx = cx / rw; g_fy = cy / rh;
    int nearest = s >= 2.0 || g_panning;
    double inv = 1.0 / s;
    int32_t du = (int32_t)(inv * 65536.0);
    int32_t ax, ay;   /* source step per screen x */
    switch (q) { case 1: ax = 0; ay = -du; break; case 2: ax = -du; ay = 0; break;
                 case 3: ax = 0; ay = du; break; default: ax = du; ay = 0; break; }
    int64_t wl = (int64_t)w << 16, hl = (int64_t)h << 16;
    for (int y = 0; y < SCREEN_H; ++y) {
        uint32_t *row = (uint32_t *)((unsigned char *)dst + (size_t)y * (size_t)pitch);
        double u = cx + (0.5 - SCREEN_W / 2.0) * inv, v = cy + (y + 0.5 - SCREEN_H / 2.0) * inv;
        double sx, sy;   /* turned (u, v) back to picture coordinates */
        switch (q) { case 1: sx = v; sy = h - u; break; case 2: sx = w - u; sy = h - v; break;
                     case 3: sx = w - v; sy = u; break; default: sx = u; sy = v; break; }
        int64_t fx = (int64_t)(sx * 65536.0), fy = (int64_t)(sy * 65536.0);
        for (int x = 0; x < SCREEN_W; ++x, fx += ax, fy += ay) {
            if (fx < 0 || fy < 0 || fx >= wl || fy >= hl) { row[x] = CANVAS; continue; }
            if (nearest) { row[x] = p->px[(size_t)(fy >> 16) * (size_t)w + (size_t)(fx >> 16)]; continue; }
            int64_t bx = fx - 32768, by = fy - 32768;
            int x0 = bx < 0 ? 0 : (int)(bx >> 16), y0 = by < 0 ? 0 : (int)(by >> 16);
            unsigned wx = bx < 0 ? 0 : (unsigned)((bx >> 8) & 255), wy = by < 0 ? 0 : (unsigned)((by >> 8) & 255);
            int x1 = x0 + 1 < w ? x0 + 1 : x0, y1 = y0 + 1 < h ? y0 + 1 : y0;
            const uint32_t *r0 = p->px + (size_t)y0 * (size_t)w, *r1 = p->px + (size_t)y1 * (size_t)w;
            row[x] = 0xFF000000u | lerp(lerp(r0[x0], r0[x1], wx), lerp(r1[x0], r1[x1], wx), wy);
        }
    }
}

SDL_Texture *phv_view_texture(SDL_Renderer *r) {
    if (!loaded()) return NULL;
    if (!g_view) {
        g_view = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);
        if (!g_view) return NULL;
        g_dirty = 1;
    }
    if (g_dirty) {
        void *px; int pitch;
        if (SDL_LockTexture(g_view, NULL, &px, &pitch) != 0) return NULL;
        compose((uint32_t *)px, pitch);
        SDL_UnlockTexture(g_view);
        g_dirty = 0;
    }
    return g_view;
}

void phv_shutdown(void) {
    if (g_timer) { SDL_RemoveTimer(g_timer); g_timer = 0; }
    phv_pic_free(&phv_cur);
    phv_pic_free(&phv_next);
    if (g_view) { SDL_DestroyTexture(g_view); g_view = NULL; }
}
