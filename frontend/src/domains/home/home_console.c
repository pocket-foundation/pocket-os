/* SPDX-License-Identifier: AGPL-3.0-only */
/* Home, console ui: Full-bleed wallpaper (user's wallpaper or stock "hills")
 * with a row of 1:1 frosted-glass tiles (4 in view, the next and previous
 * peeking in at the edges so the row reads as more, smooth scroll,
 * no zoom) and a translucent glass mini-player pill above the row when music
 * or video is loaded. */
#include "domains/home/home_priv.h"
#include "domains/media/media_session.h"
#include "core/app_icon.h"
#include "core/fun.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/sprite.h"
#include "core/sys_notice.h"
#include "core/types.h"
#include "core/ui.h"
#include "core/wallpaper.h"

#include <stdio.h>
#include <string.h>

#define APP_VIS 4   /* whole tiles in view; neighbours peek in at the edges */

static const char *const k_title[HOME_KEY_COUNT] = {
    "Recents", "Games", "Music", "Video", "Photos", "Reader", "Files", "Settings"};
static const int k_icon[HOME_KEY_COUNT] = {
    ICON_RECENT, ICON_CTRL, ICON_MUSIC, ICON_VIDEO, ICON_PHOTOS, ICON_READER, ICON_FILES, ICON_SETTINGS};

enum { MP_PREV = 0, MP_PLAY, MP_NEXT, MP_OPEN, MP_COUNT };

static motion_t     g_scroll;
static kb_slide_t   g_tile_slide;
static SDL_Texture *g_wall_tex;
static int          g_wall_id = -1;
static unsigned     g_wall_gen;
static int          g_in_mp = 0;       /* 1 = focus in glass mini-player */
static int          g_mp_btn = MP_PLAY;

void home_console_enter(void) {}
void home_console_forget(void) {}
int  home_console_damage(app_ctx_t *ctx, SDL_Rect *out) { (void)ctx; (void)out; return 0; }

static int mp_alive(void) {
    const char *t = media_session_now_title();
    int active = media_session_video_active() || media_session_has_track();
    return t && t[0] && active && !media_session_now_stopped();
}

int home_console_action(app_ctx_t *ctx, input_action_t act) {
    int alive = mp_alive();
    if (!alive) g_in_mp = 0;
    if (g_in_mp) {
        if (act == ACT_DOWN || act == ACT_BACK) { g_in_mp = 0; g_home_zone = HOME_ZONE_KEYS; return 1; }
        if (act == ACT_LEFT)  { g_mp_btn = (g_mp_btn + MP_COUNT - 1) % MP_COUNT; return 1; }
        if (act == ACT_RIGHT) { g_mp_btn = (g_mp_btn + 1) % MP_COUNT; return 1; }
        if (act == ACT_CONFIRM) {
            int vid = media_session_video_active();
            if (g_mp_btn == MP_PREV) { if (vid) media_session_seek(-10); else media_session_cmd("PREV"); }
            else if (g_mp_btn == MP_PLAY) media_session_toggle_active();
            else if (g_mp_btn == MP_NEXT) { if (vid) media_session_seek(+10); else media_session_cmd("NEXT"); }
            else home_open_player(ctx);
            return 1;
        }
        return 0;
    }
    g_home_zone = HOME_ZONE_KEYS;
    if (act == ACT_UP && alive)                 { g_in_mp = 1; g_mp_btn = MP_PLAY; return 1; }
    if (act == ACT_LEFT || act == ACT_L1)       g_home_key = (g_home_key + HOME_KEY_COUNT - 1) % HOME_KEY_COUNT;
    else if (act == ACT_RIGHT || act == ACT_R1) g_home_key = (g_home_key + 1) % HOME_KEY_COUNT;
    else if (act == ACT_CONFIRM)                home_activate_key(ctx, g_home_key);
    else return 0;
    return 1;
}

static void draw_backdrop(app_ctx_t *ctx, SDL_Renderer *r) {
    int id = wall_current();
    if (id == WALL_PLAIN) { draw_rect(r, 0, 0, SCREEN_W, SCREEN_H, app_theme(ctx)->bg); return; }
    unsigned gen = wall_gen();
    if (g_wall_id != id || g_wall_gen != gen) {   /* once per change, also when it fails */
        if (g_wall_tex) SDL_DestroyTexture(g_wall_tex);
        g_wall_tex = wall_texture(r, id);
        if (!g_wall_tex && id != 1) g_wall_tex = wall_texture(r, 1);
        g_wall_id = id;
        g_wall_gen = gen;
    }
    if (g_wall_tex) {
        SDL_Rect dst = {0, 0, SCREEN_W, SCREEN_H};
        SDL_RenderCopy(r, g_wall_tex, NULL, &dst);
    }
}

static void draw_mini_player(app_ctx_t *ctx, SDL_Renderer *r, int y) {
    font_ctx_t *f = app_font(ctx);
    int w = 966, h = 176, x = (SCREEN_W - w) / 2;
    int foc = g_in_mp && !kb_focus_suppressed();

    /* Frosted glass pill backdrop */
    if (foc) draw_rrect(r, x - 4, y - 4, w + 8, h + 8, 36, (SDL_Color){255, 255, 255, 118});
    draw_rrect(r, x + 2, y + 10, w - 4, h, 34, (SDL_Color){0, 0, 0, 56});
    draw_rrect(r, x, y, w, h, 32, (SDL_Color){30, 32, 44, 178});

    /* Album art thumbnail */
    int asz = 132, ax = x + 22, ay = y + (h - asz) / 2;
    int vid = media_session_cur_video(), playing = media_session_now_playing();
    SDL_Texture *art = vid ? NULL : media_art_now(r, MEDIA_ART_BIG);
    draw_rrect(r, ax, ay, asz, asz, 22, (SDL_Color){54, 58, 74, 210});
    if (art) {
        SDL_Rect dst = {ax, ay, asz, asz};
        SDL_RenderCopy(r, art, NULL, &dst);
    } else {
        sprite_icon(r, vid ? ICON_VIDEO : ICON_MUSIC, 58, ax + asz / 2, ay + asz / 2, (SDL_Color){244, 244, 248, 220});
    }

    /* Title + subtitle + progress line */
    const music_status_t *ms = media_session_status();
    int pos = vid ? media_prefs_get()->video_pos_sec : ms->pos_sec;
    int dur = vid ? media_video_dur(-1) : ms->dur_sec;
    int tx = ax + asz + 24, tw = w - (tx - x) - 380;
    const ui_metrics_t *m = ui_m();
    font_draw_ellipsis(f, r, media_session_now_title(), tx, kb_ty(y + 52, m->primary_px), tw, m->primary_px,
                       FONT_BOLD, (SDL_Color){248, 248, 252, 255});
    char sub[192];
    snprintf(sub, sizeof(sub), "%s \xC2\xB7 %d:%02d / %d:%02d",
             vid ? "Video" : (ms->artist[0] ? ms->artist : "Music"),
             pos > 0 ? pos / 60 : 0, pos > 0 ? pos % 60 : 0,
             dur > 0 ? dur / 60 : 0, dur > 0 ? dur % 60 : 0);
    font_draw_ellipsis(f, r, sub, tx, kb_ty(y + 96, m->secondary_px), tw, m->secondary_px, FONT_MEDIUM, (SDL_Color){206, 210, 222, 235});
    int py = y + h - 32;
    draw_rrect(r, tx, py, tw, 8, 4, (SDL_Color){255, 255, 255, 48});
    if (dur > 0 && pos > 0) {
        int fw = (int)((long long)pos * tw / dur);
        if (fw > tw) fw = tw;
        if (fw < 8) fw = 8;
        draw_rrect(r, tx, py, fw, 8, 4, (SDL_Color){248, 248, 252, 240});
    }

    /* Quick controls: Prev, Play/Pause, Next, Open */
    int bx = x + w - 358, by = y + (h - 72) / 2;
    for (int i = 0; i < MP_COUNT; ++i) {
        int bw = (i == MP_OPEN) ? 98 : 70;
        int on = foc && g_mp_btn == i;
        SDL_Color bg = on ? (SDL_Color){248, 248, 252, 246} : (SDL_Color){255, 255, 255, 34};
        SDL_Color fg = on ? (SDL_Color){26, 28, 38, 255} : (SDL_Color){248, 248, 252, 240};
        draw_rrect(r, bx, by, bw, 72, 22, bg);
        int cx = bx + bw / 2, cy = by + 36;
        if (i == MP_PREV) sprite_glyph(r, vid ? GLYPH_REW : GLYPH_PREV, 30, cx, cy, fg);
        else if (i == MP_PLAY) sprite_glyph(r, playing ? GLYPH_PAUSE : GLYPH_PLAY, 32, cx, cy, fg);
        else if (i == MP_NEXT) sprite_glyph(r, vid ? GLYPH_FF : GLYPH_NEXT, 30, cx, cy, fg);
        else font_draw_center(f, r, "Open", cx, kb_ty(cy, m->secondary_px), m->secondary_px, FONT_SEMIBOLD, fg);
        bx += bw + 12;
    }
}

static void draw_tile(app_ctx_t *ctx, SDL_Renderer *r, int key, int x, int y, int sz, int foc) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int on = foc && !g_in_mp && !kb_focus_suppressed();

    if (on) {
        draw_rrect(r, x + (sz - 68) / 2, y + sz + 14, 68, 8, 4, (SDL_Color){255, 255, 255, 240});
    }   /* no plate unless focused (user decision 2026-12-22), like the games shelf */

    static const SDL_Color k_badge[HOME_KEY_COUNT] = {
        {150, 104, 240, 236},  /* Recents: violet */
        { 58, 128, 255, 236},  /* Games: electric blue */
        {242,  82,  68, 236},  /* Music: coral */
        {232, 168,  38, 236},  /* Video: warm gold */
        { 38, 184, 138, 236},  /* Photos: emerald */
        { 46, 174, 236, 236},  /* Reader: sky cyan */
        {126,  98, 242, 236},  /* Files: violet */
        {104, 116, 142, 236},  /* Settings: cool steel */
    };
    SDL_Color fg = on ? (SDL_Color){26, 30, 42, 255} : (SDL_Color){244, 244, 248, 242};
    static const char *const k_pic[HOME_KEY_COUNT] = {"recents", "games", "music", "video", "photos", "reader", "files", "settings"};
    int psz = 124;   /* the app's own picture (core/app_icon.h), else the colour badge + glyph */
    if (!app_icon_draw(r, k_pic[key], (SDL_Rect){x + (sz - psz) / 2, y + 16, psz, psz})) {
        int bsz = 88, bx = x + (sz - bsz) / 2, by = y + 24;
        draw_rrect(r, bx, by + 4, bsz, bsz, 24, (SDL_Color){0, 0, 0, 46});
        draw_rrect(r, bx, by, bsz, bsz, 24, k_badge[key]);
        draw_ring(r, bx, by, bsz, bsz, 24, 1, (SDL_Color){255, 255, 255, 68});
        sprite_icon(r, k_icon[key], 46, bx + bsz / 2, by + bsz / 2, (SDL_Color){255, 255, 255, 255});
    }
    if (key == HOME_KEY_COUNT - 1 && sys_notice(SYS_NOTICE_UPDATE))
        draw_disc(r, x + sz - 26, y + 26, 16, th->accent);
    int lp = ui_m()->secondary_px;
    font_draw_center(f, r, k_title[key], x + sz / 2, kb_ty(y + sz - 32, lp), lp,
                     on ? FONT_BOLD : FONT_SEMIBOLD, fg);
}

void home_render_console(app_ctx_t *ctx, SDL_Renderer *r) {
    draw_backdrop(ctx, r);

    int mx = 26, avail_w = SCREEN_W - 2 * mx;
    int top = ui_content_top(), bot = ui_content_bot();
    int alive = mp_alive();
    int sz = 200, gap = 16;
    int mp_h = 176, mp_gap = 28;
    int mid_y = alive ? (top + (bot - top - (mp_h + mp_gap + sz)) / 2 - 6 + mp_h + mp_gap + sz / 2)
                      : ((top + bot) / 2 - 10);
    int pitch = sz + gap, total = HOME_KEY_COUNT * pitch - gap;
    static int first_vis = 0;
    if (g_home_key < first_vis) first_vis = g_home_key;
    if (g_home_key > first_vis + APP_VIS - 1) first_vis = g_home_key - (APP_VIS - 1);
    /* away from the ends the whole tiles sit centred, so both neighbours peek
     * in by the same amount; at the ends the row keeps its margin */
    int left = (SCREEN_W - (APP_VIS * pitch - gap)) / 2;
    int target_off = mx + first_vis * pitch - left, max_off = total - avail_w;
    if (target_off > max_off) target_off = max_off;
    if (target_off < 0) target_off = 0;
    int off = motion_follow(&g_scroll, target_off, MO_SCROLL);

    if (alive) draw_mini_player(ctx, r, mid_y - sz / 2 - mp_gap - mp_h);

    for (int i = 0; i < HOME_KEY_COUNT; ++i) {
        if (i == g_home_key) continue;
        int cx = mx + i * pitch - off;
        if (cx + sz < -20 || cx > SCREEN_W + 20) continue;
        draw_tile(ctx, r, i, cx, mid_y - sz / 2, sz, 0);
    }
    int fx = mx + g_home_key * pitch - off, fy = mid_y - sz / 2;
    if (!g_in_mp && !kb_focus_suppressed()) kb_focus_slide(r, app_theme(ctx), &g_tile_slide, fx, fy, sz, sz);
    else kb_slide_jump(&g_tile_slide);
    draw_tile(ctx, r, g_home_key, fx, fy, sz, 1);

    if (!motion_running(&g_scroll)) fun_enter_static();
}
