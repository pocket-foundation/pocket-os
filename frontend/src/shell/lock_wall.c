/* SPDX-License-Identifier: AGPL-3.0-only */
/* Lock screen wallpaper: the lock's texture, the full-size look and the crop editor
 * (docs/ux/lock-wallpaper.md; data and files: core/wallpaper.h).
 *
 * Texture: read when the lock screen first draws, freed on unlock. One
 * 1024x768 texture (3 MB); the frame-skip in lock_draw.c still applies, so a
 * wallpaper adds one opaque copy to the frames that are drawn anyway.
 *
 * Editor: a full-screen overlay over any screen (Settings, Photos, Files ask
 * for it through wall_edit_request). What it shows is what the lock screen
 * will show: the picture at the chosen crop, graded, with the real status
 * line, clock and date on top. A picture is decoded once (the Photos decoder:
 * EXIF turn, size limits, <= 2048x1536 kept), the view is re-cropped only on
 * input, and A writes the 1024x768 result. D-pad moves, L2 / R2 zoom out /
 * in (the zoom keys everywhere, user decision D2), A sets, B cancels.
 *
 * Look: the picker opens a wallpaper full size the same way. Left / Right walk
 * through its collection, X jumps to a random one, A uses it, B goes back. */
#include "shell/shell_priv.h"
#include "core/draw.h"
#include "core/kb.h"
#include "core/ui.h"
#include "core/wallpaper.h"
#include "domains/photos/photos_decode.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NPX ((size_t)SCREEN_W * SCREEN_H)

/* ---- the lock screen's texture ---- */

static SDL_Texture *g_tex;
static int          g_tex_id = -1;
static unsigned     g_tex_gen;

void lock_wall_free(void) {
    if (g_tex) SDL_DestroyTexture(g_tex);
    g_tex = NULL;
    g_tex_id = -1;
}

int lock_wall_draw(SDL_Renderer *r) {
    int id = wall_current();
    if (id == WALL_PLAIN) { lock_wall_free(); return 0; }
    if (g_tex_id != id || g_tex_gen != wall_gen()) {   /* also remembers a failed read: no retry per frame */
        lock_wall_free();
        g_tex = wall_texture(r, id);
        g_tex_id = id;
        g_tex_gen = wall_gen();
    }
    if (!g_tex) return 0;
    SDL_RenderCopy(r, g_tex, NULL, NULL);
    return 1;
}

/* ---- editor ---- */

enum { ED_OFF = 0, ED_OPENING, ED_LOAD, ED_READY };
#define ZOOM_STEP 1.2
#define PAN_PX    48.0    /* screen px per press */
#define UPSCALE   2.0     /* zoom stops at 2 screen px per kept pixel */
#define TOO_SMALL 4.0     /* refused: would need more than 4x to fill the screen */

static struct {
    int          st, id, back, dirty;   /* back: photo = shell_back() once set; look = the tab Left / Right walk through */
    char         path[1024];
    uint32_t    *src, *view;      /* decoded picture; the 1024x768 view */
    int          sw, sh;
    double       cx, cy, scale, cover, max;
    SDL_Texture *tex;
} E;

static int cropping(void) { return E.id == WALL_CUSTOM && E.path[0]; }   /* else: a look at a finished one */
int lock_wall_edit_open(void) { return E.st != ED_OFF; }
int lock_wall_edit_busy(void) { return E.st == ED_OPENING || E.st == ED_LOAD; }

void lock_wall_edit_close(void) {
    free(E.src);
    free(E.view);
    if (E.tex) SDL_DestroyTexture(E.tex);
    memset(&E, 0, sizeof(E));
}

void lock_wall_shutdown(void) { lock_wall_edit_close(); lock_wall_free(); }

void lock_wall_edit_frame(void) {
    int id, back;
    char path[1024];
    if (lock_active() || !wall_edit_take(&id, path, sizeof(path), &back)) return;
    lock_wall_edit_close();
    E.id = id; E.back = back;
    memcpy(E.path, path, sizeof(E.path));
    E.st = cropping() ? ED_OPENING : ED_LOAD;   /* a finished picture reads fast enough to need no notice */
}

static void clamp(void) {
    if (E.scale < E.cover) E.scale = E.cover;
    if (E.scale > E.max) E.scale = E.max;
    double hw = SCREEN_W / 2.0 / E.scale, hh = SCREEN_H / 2.0 / E.scale;
    if (E.cx < hw) E.cx = hw;
    if (E.cx > E.sw - hw) E.cx = E.sw - hw;
    if (E.cy < hh) E.cy = hh;
    if (E.cy > E.sh - hh) E.cy = E.sh - hh;
}

/* NULL = ready, else why not (lowercase toast). */
static const char *load(void) {
    if (!cropping()) {
        free(E.view);
        E.view = E.id == WALL_PLAIN ? NULL : wall_pixels(E.id);
        return E.view || E.id == WALL_PLAIN ? NULL : "This wallpaper is missing";
    }
    phd_result_t res;
    memset(&res, 0, sizeof(res));
    int err = phd_load(E.path, 0, 0, 0, 2048, 2048, 2048L * 1536L, 0xFF000000u, &res);
    if (err != PHD_OK || !res.px) {
        free(res.px);
        return err == PHD_TOO_BIG ? "This picture is too large" : "Can't open this picture";
    }
    E.src = res.px; E.sw = res.w; E.sh = res.h;
    double kx = (double)SCREEN_W / E.sw, ky = (double)SCREEN_H / E.sh;
    E.cover = kx > ky ? kx : ky;
    if (E.cover > TOO_SMALL) return "This picture is too small for a wallpaper";
    E.max = E.cover > UPSCALE ? E.cover : UPSCALE;
    E.scale = E.cover; E.cx = E.sw / 2.0; E.cy = E.sh / 2.0;
    return (E.view = malloc(NPX * sizeof(*E.view))) ? NULL : "Not enough memory for this picture";
}

static int can_zoom(void) { return cropping() && E.max > E.cover * 1.01; }
static int can_move(void) {
    return cropping() && (E.sw * E.scale > SCREEN_W + 1 || E.sh * E.scale > SCREEN_H + 1 || can_zoom());
}

/* Left / Right: the neighbour in the tab, stopping at the ends; files that are gone are passed over. */
static int neighbour(int dir) {
    int ids[WALL_SET_MAX], n = wall_tab_items(E.back, ids), at = -1;
    for (int i = 0; i < n; ++i) if (ids[i] == E.id) at = i;
    for (int i = at + dir; at >= 0 && i >= 0 && i < n; i += dir) if (wall_readable(ids[i])) return ids[i];
    return WALL_NONE;
}

static void look(app_ctx_t *ctx, input_action_t act) {
    int to = act == ACT_LEFT ? neighbour(-1) : act == ACT_RIGHT ? neighbour(+1) : act == ACT_CTX ? wall_surprise(E.id) : WALL_NONE;
    if (act == ACT_BACK || act == ACT_CONFIRM) {
        int id = E.id, daily = wall_daily();
        if (act == ACT_CONFIRM && wall_use(id) != 0) { shell_toast(ctx, "Could not save the wallpaper", 1); return; }
        if (act == ACT_CONFIRM) shell_toast(ctx, daily ? "Wallpaper set \xC2\xB7 daily change is off" : "Wallpaper set", 0);
        wall_look_done(id);
        lock_wall_edit_close();
    } else if (to != WALL_NONE && to != E.id) {
        if (act == ACT_CTX) E.back = wall_set_of(to);
        E.id = to;
        E.st = ED_LOAD;
    }
}

void lock_wall_edit_action(app_ctx_t *ctx, input_action_t act) {
    if (!cropping()) { look(ctx, act); return; }
    if (act == ACT_BACK) { lock_wall_edit_close(); return; }
    if (E.st != ED_READY) return;
    if (act == ACT_CONFIRM) {
        int back = E.back;
        wall_crop(E.src, E.sw, E.sh, E.cx, E.cy, E.scale, E.view);   /* ungraded: the grade is applied on load */
        E.dirty = 1;
        if (wall_save_custom(E.view) != 0 || wall_use(E.id) != 0) { shell_toast(ctx, "Could not save the wallpaper", 1); return; }
        lock_wall_edit_close();
        shell_toast(ctx, "Wallpaper set", 0);
        if (back) shell_back(ctx);
        return;
    }
    double step = PAN_PX / E.scale;
    if (act == ACT_LEFT) E.cx -= step;
    else if (act == ACT_RIGHT) E.cx += step;
    else if (act == ACT_UP) E.cy -= step;
    else if (act == ACT_DOWN) E.cy += step;
    else if (act == ACT_R2) E.scale *= ZOOM_STEP;
    else if (act == ACT_L2) E.scale /= ZOOM_STEP;
    else return;
    clamp();
    E.dirty = 1;
}

/* "fjord · nature 3 of 12" on a dark pill above the keys. */
static void look_chip(app_ctx_t *ctx, SDL_Renderer *r) {
    int ids[WALL_SET_MAX], tab = wall_set_of(E.id), n = tab ? wall_tab_items(tab, ids) : 0, at = 0;
    char txt[80];
    for (int i = 0; i < n; ++i) if (ids[i] == E.id) at = i + 1;
    if (tab) snprintf(txt, sizeof(txt), "%s \xC2\xB7 %s %d of %d", wall_name(E.id), wall_tab_name(tab), at, n);
    else snprintf(txt, sizeof(txt), "%s", wall_name(E.id));
    int px = ui_console() ? ui_m()->hint_px : 18, h = px * 2, w = font_measure(ctx->font, txt, px, FONT_MEDIUM) + 2 * h / 2 + 4;
    int cy = ui_console() ? 632 : 644;
    draw_rrect(r, (SCREEN_W - w) / 2, cy - h / 2, w, h, h / 2, (SDL_Color){20, 21, 24, 255});
    font_draw_center(ctx->font, r, txt, SCREEN_W / 2, kb_ty(cy, px), px, FONT_MEDIUM, (SDL_Color){232, 232, 236, 255});
}

void lock_wall_edit_render(app_ctx_t *ctx, SDL_Renderer *r) {
    int saved = ctx->theme_idx;
    ctx->theme_idx = lock_theme_idx(ctx);   /* the lock's dark palette, as the result will be shown */
    const theme_t *th = app_theme(ctx);
    if (E.st == ED_LOAD) {
        const char *why = load();
        if (why) {
            ctx->theme_idx = saved;
            lock_wall_edit_close();
            shell_toast(ctx, why, 1);
            return;
        }
        E.st = ED_READY;
        E.dirty = 1;
    }
    if (E.st == ED_OPENING) {   /* shown first; the decode runs at the start of the next frame */
        int px = ui_console() ? ui_m()->primary_px : 22;
        draw_rect(r, 0, 0, SCREEN_W, SCREEN_H, th->bg);
        font_draw_center(ctx->font, r, "Opening picture\xE2\x80\xA6",
                         SCREEN_W / 2, kb_ty(SCREEN_H / 2, px), px, FONT_MEDIUM, th->text);
        E.st = ED_LOAD;
        ctx->theme_idx = saved;
        return;
    }
    if (E.dirty) {
        if (cropping()) { wall_crop(E.src, E.sw, E.sh, E.cx, E.cy, E.scale, E.view); wall_grade(E.view); }
        if (!E.view && E.tex) { SDL_DestroyTexture(E.tex); E.tex = NULL; }   /* plain */
        if (E.view && !E.tex) E.tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);
        if (E.tex) SDL_UpdateTexture(E.tex, NULL, E.view, SCREEN_W * 4);
        E.dirty = 0;
    }
    if (E.tex) SDL_RenderCopy(r, E.tex, NULL, NULL);
    else draw_rect(r, 0, 0, SCREEN_W, SCREEN_H, th->bg);
    lock_preview_draw(ctx, r, th);

    const char *keys[4], *labels[4];
    int n = 0;
    if (!cropping()) {
        look_chip(ctx, r);
        if (neighbour(-1) || neighbour(+1)) { keys[n] = "Left/Right"; labels[n++] = "Next"; }
        keys[n] = "X"; labels[n++] = "Surprise";
    }
    if (can_move()) { keys[n] = "D-Pad"; labels[n++] = "Move"; }
    if (can_zoom()) { keys[n] = "L2/R2"; labels[n++] = "Zoom"; }
    keys[n] = "A"; labels[n++] = cropping() ? "Set" : "Use";
    keys[n] = "B"; labels[n++] = cropping() ? "Cancel" : "Back";
    theme_t wt = *th;
    wt.muted = wt.text;
    lock_center_hints(ctx, r, &wt, ui_console() ? 688 : 696, keys, labels, n);
    ctx->theme_idx = saved;
}
