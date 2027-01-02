/* SPDX-License-Identifier: AGPL-3.0-only */
/* Draws Home in the new look: dot pictures and numbers on flat tiles, cream for the chosen one (home_dots.h). */
#include "domains/home/home_dots.h"
#include "core/audio_out.h"
#include "core/clock.h"
#include "core/dev_mode.h"
#include "core/dots.h"
#include "core/home_data.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/motion.h"
#include "core/moves.h"
#include "core/prefs.h"
#include "core/sys_hw.h"
#include "core/sys_notice.h"
#include "core/types.h"
#include "core/ui.h"
#include "domains/media/media_session.h"

#include <stdio.h>
#include <string.h>

#define RAD 20
#define CLOCK (SDL_Rect){646, 6, 180, 180}

typedef struct { SDL_Renderer *r; font_ctx_t *f; const theme_t *th; SDL_Rect q; int foc; } pen_t;   /* q, foc: the tile being drawn */
typedef struct { SDL_Rect q; SDL_Color bg, ink, mut, off; } tile_t;

static tile_t tile(const pen_t *p, SDL_Rect q, int foc, int on) {
    const theme_t *th = p->th;
    tile_t t = {q, th->surface, th->text, th->muted, th->track};
    if (on) { t.bg = DOTS_ON; t.mut = DOTS_ON_MUT; t.off = DOTS_ON_OFF; }
    if (foc && !kb_focus_suppressed()) { t.bg = th->inv_fill; t.ink = th->inv_fg; t.mut = th->inv_muted; t.off = DOTS_FOC_OFF; }
    draw_rrect(p->r, q.x, q.y, q.w, q.h, RAD, t.bg);
    return t;
}
static tile_t app(const pen_t *p, int on) { return tile(p, p->q, p->foc, on); }

/* The name at the bottom of a tile, what there is at its right. */
static void label(const pen_t *p, const tile_t *t, const char *name, const char *right) {
    int px = ui_px(24), rp = ui_px(18), cy = t->q.y + t->q.h - 26, w = t->q.w - 38;
    if (right && right[0]) {
        int style = right[0] >= '0' && right[0] <= '9' ? FONT_MONO : FONT_MEDIUM, rw = font_measure(p->f, right, rp, style);
        if (font_measure(p->f, name, px, FONT_SEMIBOLD) + rw + 10 <= w) {
            font_draw(p->f, p->r, right, t->q.x + t->q.w - 18 - rw, kb_ty(cy, rp), rp, style, t->mut);
            w -= rw + 10;
        }
    }
    font_draw_ellipsis(p->f, p->r, name, t->q.x + 20, kb_ty(cy, px), w, px, FONT_SEMIBOLD, t->ink);
}

static void clock_tile(const pen_t *p) {
    char s[16], *m;
    tile_t t = tile(p, CLOCK, 0, 0);
    clock_hm(s, sizeof(s), prefs_get()->time_24h);
    if ((m = strchr(s, ':')) == NULL) return;
    *m++ = '\0';
    m[2] = '\0';   /* the tile has room for the hour and the minute */
    mv_digits(p->r, MV_D_HOME_H, s, 736, 26, 7.2f, t.ink, DOTS_CENTER);
    mv_digits(p->r, MV_D_HOME_M, m, 736, 102, 7.2f, t.mut, DOTS_CENTER);
}

static void battery_tile(const pen_t *p) {
    tile_t t = tile(p, (SDL_Rect){838, 6, 180, 180}, 0, 0);
    int pct = -1, chg = 0, x = 856;
    sys_hw_get_battery(&pct, &chg);
    if (pct >= 0) {
        char s[8];
        snprintf(s, sizeof(s), "%d%%", pct);
        dots_text(p->r, s, 856, 30, pct > 99 ? 5.4f : 6, t.ink, DOTS_LEFT);
        int n = (pct + 2) / 5;
        dots_level(p->r, 854, 104, 10, 2, n < 1 ? 1 : n, 14.6f, 0.8f, chg || pct < 15 ? DOTS_LIVE : t.ink, t.off);
    }
    int wifi = home_fact(HOME_WIFI);
    if (wifi != -1) { dots_pic(p->r, "wifi", x, 160, 2.4f, wifi > 0 && wifi <= 4 ? t.ink : t.off, DOTS_LEFT); x += 48; }
    if (audio_out_bt()) { dots_pic(p->r, "ear", x, 160, 2.4f, t.ink, DOTS_LEFT); x += 48; }
    if (prefs_get()->dnd) dots_pic(p->r, "moon", x, 160, 2.4f, t.ink, DOTS_LEFT);
}

/* The largest of a few sizes that fits, else two lines. */
static void title(const pen_t *p, const char *s, int x, int cy, int w, SDL_Color c) {
    static const int k_px[] = {60, 52, 44, 38, 32};
    int i = 0, last = (int)(sizeof(k_px) / sizeof(k_px[0])) - 1;
    while (i < last && font_measure(p->f, s, k_px[i], FONT_SEMIBOLD) > w) ++i;
    if (font_measure(p->f, s, k_px[i], FONT_SEMIBOLD) > w) kb_wrap(p->r, p->f, s, x, cy - 34, w, 25, 31, 2, FONT_SEMIBOLD, c);
    else font_draw(p->f, p->r, s, x, kb_ty(cy, k_px[i]), k_px[i], FONT_SEMIBOLD, c);
}

/* L1 and R1: the next game pushes the picture of the one before out of the tile. */
static mv_t     g_side;
static int      g_at, g_from, g_way, g_slid;   /* the one shown; from which, which way; the last frame was in the middle */
static unsigned g_seen;
static mv_flow_t g_fill;
static int      g_unread;   /* a picture that is not there yet: looked for every frame */

static void look(void) {   /* once a frame: what changed since the one before */
    unsigned now = motion_frames();
    input_action_t a = mv_act(), dir = a;
    if (now == g_seen) return;
    int at = hd_game_at(), next = g_seen == now - 1 && mv_pressed(), old = g_fill.to;
    if (a == ACT_L1 || a == ACT_R1) dir = old == HOME_KEY_GAMES || old == HOME_KEY_MUSIC ? ACT_LEFT : ACT_UP;
    mv_flow_see(&g_fill, g_home_key, dir, a == dir);
    if (at != g_at) {
        g_from = g_at; g_at = at; g_slid = 1;
        g_way = a == ACT_L1 ? -1 : 1;
        g_side.dur = 0;
        if (next && (a == ACT_L1 || a == ACT_R1)) mv_start(&g_side, MV_SIDE, 200, 0);
    }
    g_seen = now;
}

static void picture(const pen_t *p, const recent_item_t *it, SDL_Rect pic, SDL_Color off, home_game_t *g) {
    home_game(p->r, it, pic.w, pic.h, g);
    if (!g->pic) g_unread = 1;
    if (g->pic) SDL_RenderCopy(p->r, g->pic, NULL, &pic);
    else dots_pic(p->r, "pad", pic.x + pic.w / 2, pic.y + pic.h / 2, 14, off, DOTS_CENTER);
}

static void last_tile(const pen_t *p) {
    tile_t t = app(p, 0);
    const recent_item_t *it = hd_game();
    int x = t.q.x, y = t.q.y, w = t.q.w, h = t.q.h, px = ui_px(22), sp = ui_px(18);
    if (!it) {
        dots_pic(p->r, "pad", x + w / 2, y + 170, 16, t.ink, DOTS_CENTER);
        dots_text(p->r, "Nothing played yet", x + 28, y + 330, 5.2f, t.ink, DOTS_LEFT);
        kb_wrap(p->r, p->f, "Your last game will wait here, with a picture of where you left it", x + 30, y + 404, w - 60, px, px * 4 / 3, 2, FONT_MEDIUM, t.mut);
        return;
    }
    home_game_t g = {0};
    SDL_Rect pic = {x, y, w, h - 116};
    draw_rect(p->r, pic.x, pic.y + RAD, pic.w, pic.h - RAD, p->th->surface_2);
    draw_rrect(p->r, pic.x, pic.y, pic.w, 2 * RAD, RAD, p->th->surface_2);
    const recent_item_t *old = mv_on(&g_side) ? hd_game_n(g_from) : NULL;
    mv_clip_t c;
    if (old && mv_clip(p->r, pic, &c)) {
        int gone = (int)((float)pic.w * motion_ease(mv_at(&g_side)) + 0.5f);
        picture(p, old, (SDL_Rect){pic.x - g_way * gone, pic.y, pic.w, pic.h}, t.off, &g);
        memset(&g, 0, sizeof(g));
        picture(p, it, (SDL_Rect){pic.x + g_way * (pic.w - gone), pic.y, pic.w, pic.h}, t.off, &g);
        mv_unclip(p->r, &c);
    } else picture(p, it, pic, t.off, &g);
    /* only the two upper corners show the black around: the lower ones are covered by the text */
    if (mv_clip(p->r, (SDL_Rect){pic.x, pic.y, pic.w, RAD}, &c)) { dots_round(p->r, pic, RAD, p->th->bg); mv_unclip(p->r, &c); }
    char when[RECENTS_MAX];
    if (g.when[0]) snprintf(when, sizeof(when), "%s", g.when);
    else recents_fmt_when(it->ts, when, sizeof(when));
    int tag = g.tag[0] ? dots_caps_w(g.tag, 4) : 0, cy = y + h - 68;
    title(p, it->title, x + 24, cy, w - 24 - 22 - (tag ? tag + 24 : 0), t.ink);
    if (tag) dots_caps(p->r, g.tag, x + w - 22, cy - 14, 4, t.ink, DOTS_RIGHT);
    font_draw_right(p->f, p->r, when, x + w - 22, kb_ty(y + h - 24, sp), sp, FONT_MEDIUM, t.mut);
    int n = hd_games();
    for (int i = 0; n > 1 && i < n; ++i) dots_field(p->r, x + 22 + i * 16, y + h - 32, 1, 1, i == hd_game_at(), 14, 0.8f, DOTS_LIVE, t.off);
}

static void games_tile(const pen_t *p) {
    tile_t t = app(p, 0);
    int n = home_fact(HOME_GAMES), sys = home_fact(HOME_SYSTEMS);
    char s[16] = "", right[48] = "";
    if (n > 0) snprintf(s, sizeof(s), "%d", n);
    if (n == 0) snprintf(right, sizeof(right), "None yet");
    else if (sys > 0) snprintf(right, sizeof(right), "on %d %s", sys, sys == 1 ? "system" : "systems");
    dots_pic(p->r, "pad", t.q.x + 22, t.q.y + 56, 7, t.ink, DOTS_LEFT);
    if (s[0]) dots_text(p->r, s, t.q.x + t.q.w - 22, t.q.y + (n > 999 ? 32 : 24), n > 9999 ? 5.4f : n > 999 ? 6 : 8, t.ink, DOTS_RIGHT);
    label(p, &t, "Games", right);
}

/* Five little columns that move on with the song, a step each second. */
static void bars(const pen_t *p, int x, int y, int pos, int live, SDL_Color c) {
    static const int k_h[7] = {2, 4, 3, 5, 2, 3, 4};
    char key[24];
    int s = live ? (pos % 7 + 7) % 7 : 7;
    snprintf(key, sizeof(key), "bars%d", s);
    if (!dots_have(p->r, key) && dots_open(32, 32)) {
        for (int i = 0; i < 5; ++i) for (int j = 0; j < (s == 7 ? 1 : k_h[(i + s) % 7]); ++j) dots_put(((float)i + 0.5f) * 6, 31 - ((float)j + 0.5f) * 6, 5.2f);
        dots_close(p->r, key);
    }
    dots_show(p->r, key, x, y, c);
}

static void music_tile(const pen_t *p) {
    int song = hd_song(), playing = song && media_session_now_playing(), vid = song && media_session_cur_video();
    tile_t t = app(p, playing);
    int x = t.q.x, cy = t.q.y + t.q.h / 2, px = ui_px(23), sp = ui_px(19), room = t.q.w;
    if (!song) {
        dots_pic(p->r, "note", x + 24, cy, 6, t.ink, DOTS_LEFT);
        font_draw(p->f, p->r, "Music", x + 128, kb_ty(cy - 15, ui_px(24)), ui_px(24), FONT_SEMIBOLD, t.ink);
        font_draw_ellipsis(p->f, p->r, "Nothing is playing", x + 128, kb_ty(cy + 18, sp), room - 142, sp, FONT_MEDIUM, t.mut);
        return;
    }
    SDL_Rect a = {x + 12, t.q.y + 12, t.q.h - 24, t.q.h - 24};
    SDL_Texture *art = vid ? NULL : media_art_now(p->r, MEDIA_ART_BIG);
    if (art) { SDL_RenderCopy(p->r, art, NULL, &a); dots_round(p->r, a, 10, t.bg); }
    else dots_pic(p->r, vid ? "tv" : "note", a.x + a.w / 2, cy, 6, t.ink, DOTS_CENTER);
    const music_status_t *ms = media_session_status();
    int tx = a.x + a.w + 16, tw = x + room - 18 - tx;
    font_draw_ellipsis(p->f, p->r, media_session_now_title(), tx, kb_ty(cy - 28, px), tw, px, FONT_SEMIBOLD, t.ink);
    font_draw_ellipsis(p->f, p->r, vid ? "Video" : ms->artist[0] ? ms->artist : "Unknown artist", tx, kb_ty(cy + 1, sp), tw - 44, sp, FONT_MEDIUM, t.mut);
    font_draw_ellipsis(p->f, p->r, playing ? "Playing" : "Paused", tx, kb_ty(cy + 29, sp), tw - 44, sp, FONT_SEMIBOLD, t.mut);
    bars(p, x + room - 18 - 32, cy + 6, vid ? media_prefs_get()->video_pos_sec : ms->pos_sec, playing, playing ? DOTS_LIVE : t.mut);
}

static void small(const pen_t *p, int key, const char *pic, const char *name, int count) {
    tile_t t = app(p, 0);
    char n[16] = "";
    if (count > 0) snprintf(n, sizeof(n), "%d", count);
    dots_pic(p->r, pic, t.q.x + t.q.w / 2, t.q.y + 66, 7, t.ink, DOTS_CENTER);
    label(p, &t, name, n);
    if (key == HOME_KEY_SETTINGS && sys_notice(SYS_NOTICE_UPDATE)) draw_disc(p->r, t.q.x + t.q.w - 24, t.q.y + 24, 14, DOTS_LIVE);
}

static void files_tile(const pen_t *p) {
    tile_t t = app(p, 0);
    long long left, all = hd_card(&left);
    char s[24] = "";
    if (all > 0) {
        snprintf(s, sizeof(s), "%lld GB", left / 1000000000LL);
        dots_field(p->r, t.q.x + 15, t.q.y + 22, 10, 5, (int)((all - left) * 50 / all), 15, 0.8f, t.ink, t.off);
    } else dots_pic(p->r, "folder", t.q.x + t.q.w / 2, t.q.y + 66, 7, t.ink, DOTS_CENTER);
    label(p, &t, "Files", s);
}

static void one(void *ud, int key, SDL_Rect q, int foc) {
    pen_t p = *(const pen_t *)ud;
    p.q = q;
    p.foc = foc;
    if (key == HOME_KEY_RECENTS) last_tile(&p);
    else if (key == HOME_KEY_GAMES) games_tile(&p);
    else if (key == HOME_KEY_MUSIC) music_tile(&p);
    else if (key == HOME_KEY_FILES) files_tile(&p);
    else if (key == HOME_KEY_VIDEO) small(&p, key, "tv", "Video", home_fact(HOME_VIDEOS));
    else if (key == HOME_KEY_PHOTOS) small(&p, key, "hill", "Photos", -1);
    else if (key == HOME_KEY_READER) small(&p, key, "book", "Reader", home_fact(HOME_BOOKS));
    else small(&p, key, "knobs", "Settings", -1);
}

void home_dots_render(app_ctx_t *ctx, SDL_Renderer *r) {
    pen_t p = {r, app_font(ctx), app_theme(ctx), {0, 0, 0, 0}, 0};
    home_dots_first();
    home_dots_sync();
    look();
    for (int key = 0; key < HOME_KEY_COUNT; ++key) {
        SDL_Rect q = hd_tile(key), room = {q.x - 6, q.y - 6, q.w + 12, q.h + 12};
        if (mv_shows(r, room)) mv_flow_tile(r, &g_fill, key, q, one, &p);
    }
    clock_tile(&p);   /* always: it sees the minute change */
    if (mv_shows(r, (SDL_Rect){838, 6, 180, 180})) battery_tile(&p);
}

/* What is to be drawn again. Nothing moves: a speck, so that the two seconds after a press are not drawn whole for
 * nothing; the shell draws all of it every 300 ms anyway (shell_partial.c), a song goes on at that pace. */
int home_dots_damage(SDL_Rect *out) {
    home_dots_sync();
    look();
    int n = mv_flow_damage(&g_fill, hd_tile, out, SCREEN_DAMAGE_MAX - 2), side = mv_on(&g_side), clock = mv_digits_on(MV_D_HOME_H) || mv_digits_on(MV_D_HOME_M);
    static int ticked;
    if (side || g_slid || g_unread) out[n++] = hd_tile(HOME_KEY_RECENTS);
    if (clock || ticked) out[n++] = CLOCK;
    g_slid = side;
    g_unread = 0;
    ticked = clock;
    if (!n && motion_step() <= 0 && dev_snapshot_active()) return 0;
    if (!n) out[n++] = (SDL_Rect){0, 0, 1, 1};
    return n;
}
