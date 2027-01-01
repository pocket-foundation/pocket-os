/* SPDX-License-Identifier: AGPL-3.0-only */
/* Fullscreen mode (docs/ux/01-media-apps.md §2.3 music, §3.3 video): edge to
 * edge in the display palette, no top bar, no hint bar.
 *
 *   music: the visualiser (or the cover) is the hero across the top; a lower
 *          third holds the cover, state, title, artist and a slim progress
 *          line. The key legend shows only while the overlay is up.
 *   video: the picture; the overlay is one flat dark band at the bottom.
 *
 * Console ui: the overlay is the controller of the player page (media_pad.c),
 * at the same place, with the title in its corner. Modern ui: a band with
 * title, progress line and the keys in two lines (media_deck.c).
 *
 * The overlay shows on entry and on any key (media_screen.c flash_hud) and
 * hides once g_mui.hud_until passes (playing or paused); B hides it at once,
 * a second B leaves fullscreen. */
#include "domains/media/media_ui.h"
#include "domains/media/media_dots.h"
#include "domains/media/media_session.h"
#include "domains/media/video_player.h"
#include "core/fun.h"
#include "core/prof.h"
#include "core/sprite.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

#define FS_X   56            /* text / legend inset */
#define FS_R   (SCREEN_W - 56)

typedef struct { int title, sub, meta, time, bar, art, prog_cy, leg_cy, leg_step; } fs_m_t;

static fs_m_t fs_metrics(void) {
    const ui_metrics_t *m = ui_m();
    if (m->console) {   /* the lower third is a fixed box: bigger text sizes stop at what fits it */
        int t = m->title_px < 40 ? m->title_px : 40, s2 = m->secondary_px < 24 ? m->secondary_px : 24, mp = m->meta_px < 20 ? m->meta_px : 20;
        return (fs_m_t){t, s2, mp, mp, 10, 176, 636, 686, 50};
    }
    return (fs_m_t){32, 20, 16, 16, 6, 160, 650, 694, 44};
}

/* The key kit in the display palette: neutral chips on display_line. */
static theme_t disp_theme(const theme_t *th) {
    theme_t d = *th;
    d.surface = th->display_line; d.surface_2 = th->display_line;
    d.text = th->display_ink;     d.muted = th->display_muted;
    d.bg = th->display_bg;
    return d;
}

typedef struct { const char *key, *lbl, *val; } fs_leg_t;   /* val (nullable): the switch's value, in ink */

static int legend_w(font_ctx_t *f, const theme_t *d, const fs_leg_t *l, int n, int px, int gap, int vals) {
    int w = 0;
    for (int i = 0; i < n; ++i) {
        w += kb_keychip(NULL, f, d, 0, 0, l[i].key) + 10 + font_measure(f, l[i].lbl, px, FONT_MEDIUM) + (i + 1 < n ? gap : 0);
        if (vals && l[i].val) w += 7 + font_measure_tnum(f, l[i].val, px, FONT_SEMIBOLD);
    }
    return w;
}

/* One line of keycap + label pairs, left-aligned at x, centred on cy. Before
 * anything would be cut the values go, then the gap shrinks. */
static void legend(SDL_Renderer *r, font_ctx_t *f, const theme_t *d, const fs_leg_t *l, int n, int x, int cy, int max_w) {
    const ui_metrics_t *m = ui_m();
    int px = m->meta_px, gap = m->console ? 30 : 28, vals = legend_w(f, d, l, n, px, 14, 1) <= max_w;
    while (gap > 14 && legend_w(f, d, l, n, px, gap, vals) > max_w) gap -= 2;
    for (int i = 0; i < n; ++i) {
        int kw = kb_keychip(NULL, f, d, 0, 0, l[i].key), lw = font_measure(f, l[i].lbl, px, FONT_MEDIUM);
        if (x + kw + 10 + lw > FS_R + 8) break;
        kb_keychip(r, f, d, x, cy - m->keycap_h / 2, l[i].key);
        font_draw(f, r, l[i].lbl, x + kw + 10, kb_ty(cy, px), px, FONT_MEDIUM, d->display_muted);
        x += kw + 10 + lw;
        if (vals && l[i].val) x += 7 + font_draw_tnum(f, r, l[i].val, x + 7, kb_ty(cy, px), px, FONT_SEMIBOLD, d->display_ink);
        x += gap;
    }
}

/* Both lines, in the deck's order. up: what Up does here (a song: the visualiser style). */
static void deck_legend(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int is_music, int playing, int cy, int step) {
    theme_t d = disp_theme(th);
    media_deck_item_t it[4];
    media_deck_items(is_music, it);
    char style[40];
    kb_sentence(style, sizeof(style), media_viz_style_name(media_viz_style_get()));
    const fs_leg_t l1[] = {{"A", playing ? "Pause" : "Play", NULL}, {"L1/R1", "Skip", NULL}, {"</>", "10 s", NULL},
                           {"L2/R2", is_music ? "30 s" : "60 s", NULL}};
    const fs_leg_t l2[] = {{"Up", is_music ? "Style" : it[0].label, is_music ? style : it[0].value},
                           {"Down", it[1].label, NULL}, {"F1", it[2].label, it[2].value}, {"F2", it[3].label, it[3].value},
                           {"Y", "Options", NULL}, {"X", "Exit", NULL}, {"B", "Hide", NULL}};
    legend(r, f, &d, l1, 4, FS_X, cy, FS_R - FS_X);
    legend(r, f, &d, l2, is_music ? 6 : 7, FS_X, cy + step, FS_R - FS_X);
}

/* Elapsed, slim line, total. Display only (the scrub is Left / Right). */
static void progress(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const fs_m_t *fm,
                     int x, int cy, int w, int pos, int dur) {
    char t1[16], t2[16];
    if (pos < 0) pos = 0;
    media_fmt_time(pos, t1, sizeof(t1));
    if (dur > 0) media_fmt_time(dur, t2, sizeof(t2)); else snprintf(t2, sizeof(t2), "--:--");
    int ty = kb_ty(cy, fm->time);
    int lw = font_draw_tnum(f, r, t1, x, ty, fm->time, FONT_MEDIUM, th->display_ink);
    int rw = font_draw_tnum_right(f, r, t2, x + w, ty, fm->time, FONT_MEDIUM, th->display_muted);
    int bx = x + lw + 20, bw = w - lw - rw - 40;
    double frac = dur > 0 ? (double)pos / (double)dur : 0.0;
    if (frac > 1.0) frac = 1.0;
    if (bw > 0) kb_bar(r, bx, cy - fm->bar / 2, bw, fm->bar, frac,
                       (SDL_Color){255, 255, 255, 44}, (SDL_Color){248, 248, 252, 245});
}

/* State marker + "playing · 2 of 9" caption. */
static void state_line(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int cy, int px,
                       int playing, const char *tail) {
    kb_marker(r, x, cy - 8, 16, playing ? th->display_yellow : th->display_muted);
    char buf[96];
    snprintf(buf, sizeof(buf), "%s%s", playing ? "Playing" : "Paused", tail ? tail : "");
    font_draw_tnum(f, r, buf, x + 28, kb_ty(cy, px), px, FONT_MEDIUM, th->display_muted);
}

/* Cover at any size: the big art scaled once into a cached texture (never
 * per frame); no art yet = the generated placeholder (cached in media_cover). */
static struct { SDL_Texture *tex, *src; SDL_Renderer *r; unsigned seed; int sz; } g_fa;

static void fs_art(SDL_Renderer *r, const theme_t *th, int x, int y, int sz, unsigned seed) {
    SDL_Texture *src = media_art_now(r, MEDIA_ART_BIG);
    if (!src && media_art_loading()) { draw_rrect(r, x, y, sz, sz, 10, (SDL_Color){255, 255, 255, 18}); return; }
    if (!src) { media_cover(r, x, y, sz, seed, th->display_bg); return; }
    if (sz == MEDIA_ART_BIG) { media_cover_tex(r, src, x, y, sz, th->display_bg); return; }
    if (!g_fa.tex || g_fa.src != src || g_fa.r != r || g_fa.seed != seed || g_fa.sz != sz) {
        if (g_fa.tex) SDL_DestroyTexture(g_fa.tex);
        fun_target_t sv;
        g_fa.tex = fun_target_begin(r, sz, sz, th->display_bg, &sv);
        if (g_fa.tex) {
            SDL_RenderCopy(r, src, NULL, NULL);
            fun_target_end(r, &sv);
            SDL_SetTextureBlendMode(g_fa.tex, SDL_BLENDMODE_NONE);
        }
        g_fa.src = src; g_fa.r = r; g_fa.seed = seed; g_fa.sz = sz;
    }
    media_cover_tex(r, g_fa.tex ? g_fa.tex : src, x, y, sz, th->display_bg);
}

static void fs_music(app_ctx_t *ctx, SDL_Renderer *r, int show) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const music_status_t *ms = media_session_status();
    const fs_m_t fm = fs_metrics();
    media_display_mode_t dm = media_display_mode_get();
    unsigned seed = media_seed(ms->title);
    draw_rect(r, 0, 0, SCREEN_W, SCREEN_H, th->display_bg);

    /* hero: everything above the lower third */
    const int pad = show && ui_console();
    const int low = fm.prog_cy + 14 - fm.art;          /* lower third top = cover top */
    const int hx = 40, hy = 40, hw = SCREEN_W - 80, hh = low - 28 - hy;   /* the same with the keys shown: nothing jumps */
    if (dm == DISP_ART_VIZ || dm == DISP_VIZ)
        media_viz_render(r, hx, hy, hw, hh, (int)media_viz_style_get(), ms->playing, th);
    else if (dm == DISP_ART) {
        int s = hh < MEDIA_ART_BIG ? hh : MEDIA_ART_BIG;
        fs_art(r, th, SCREEN_W / 2 - s / 2, hy + (hh - s) / 2, s, seed);
    } else {   /* no art, no visualiser: a big quiet clock */
        char t[16]; media_fmt_time(ms->pos_sec < 0 ? 0 : ms->pos_sec, t, sizeof(t));
        int px = ui_console() ? 120 : 104, w = font_measure_tnum(f, t, px, FONT_SEMIBOLD);
        font_draw_tnum(f, r, t, SCREEN_W / 2 - w / 2, kb_ty(hy + hh / 2, px), px, FONT_SEMIBOLD, th->display_ink);
    }

    if (pad) { media_pad_render(ctx, r, 1, 0, "Back"); return; }

    /* lower third */
    int tx = FS_X;
    if (dm == DISP_ART_VIZ) { fs_art(r, th, FS_X, low, fm.art, seed); tx = FS_X + fm.art + 36; }
    const int tw = FS_R - tx;
    int cnt = 0; const music_track_t *tr = media_session_queue(&cnt);
    int total = ms->count > 0 ? ms->count : cnt;
    char buf[300];
    snprintf(buf, sizeof(buf), " \xC2\xB7 %d of %d", ms->index + 1, total > 0 ? total : 1);
    int cy = low + fm.meta / 2 + 4;
    state_line(r, f, th, tx, cy, fm.meta, ms->playing, buf);
    cy += fm.meta / 2 + fm.title / 2 + (ui_console() ? 26 : 22);
    font_draw_ellipsis(f, r, ms->title[0] ? ms->title : "Untitled", tx, kb_ty(cy, fm.title), tw, fm.title,
                       FONT_SEMIBOLD, th->display_ink);
    const char *album = (ms->index >= 0 && ms->index < cnt) ? tr[ms->index].album : "";
    if (album[0] && ms->artist[0]) snprintf(buf, sizeof(buf), "%s \xC2\xB7 %s", ms->artist, album);
    else snprintf(buf, sizeof(buf), "%s", ms->artist[0] ? ms->artist : (album[0] ? album : "Unknown artist"));
    cy += fm.title / 2 + fm.sub / 2 + 16;
    font_draw_ellipsis(f, r, buf, tx, kb_ty(cy, fm.sub), tw, fm.sub, FONT_REGULAR, th->display_muted);
    progress(r, f, th, &fm, tx, fm.prog_cy, tw, ms->pos_sec, ms->dur_sec);

    if (show) deck_legend(r, f, th, 1, ms->playing, fm.leg_cy, fm.leg_step);
}

/* The video overlay band, drawn at (0, by). Opaque: on the software renderer
 * an alpha band over the moving picture was a 1024 x 168-200 px blend plus
 * all the text, keycaps and the bar again every video frame (10-20 ms while
 * the decoder threads compete for the CPU). It is drawn into a texture only
 * when its content changes (state, title, the time once a second)
 * and copied in one plain blit otherwise. */
typedef struct {
    int playing, pos, dur;
    unsigned title, deck;   /* deck: the legend's values (subtitles, speed, aspect) */
    theme_t th;
} fs_band_key_t;

static struct { SDL_Texture *t; SDL_Renderer *r; fs_band_key_t k; int bh; } g_band;

static unsigned str_hash(const char *s) {
    unsigned h = 2166136261u;
    while (s && *s) h = (h ^ (unsigned char)*s++) * 16777619u;
    return h;
}

static void fs_band(app_ctx_t *ctx, SDL_Renderer *r, const fs_band_key_t *k, const char *title, int by, int bh) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const fs_m_t fm = fs_metrics();
    const int tpx = 22;
    draw_rect(r, 0, by, SCREEN_W, bh, (SDL_Color){16, 18, 26, 255});
    draw_rect(r, 0, by, SCREEN_W, 2, (SDL_Color){255, 255, 255, 38});
    const int cy = by + 34;
    kb_marker(r, FS_X, cy - 8, 16, k->playing ? (SDL_Color){248, 248, 252, 255} : th->display_muted);
    font_draw_ellipsis(f, r, title && title[0] ? title : "Video", FS_X + 28, kb_ty(cy, tpx), FS_R - FS_X - 28, tpx,
                       FONT_SEMIBOLD, (SDL_Color){248, 248, 252, 255});
    progress(r, f, th, &fm, FS_X, by + 84, FS_R - FS_X, k->pos, k->dur);
    deck_legend(r, f, th, 0, k->playing, by + 130, fm.leg_step);
}

static void fs_video(app_ctx_t *ctx, SDL_Renderer *r, int show) {
    const theme_t *th = app_theme(ctx);
    const media_player_prefs_t *pr = media_prefs_get();
    Uint64 t0 = prof_on() ? prof_us() : 0;
    if (video_player_active()) video_player_render(r, 0, 0, SCREEN_W, SCREEN_H);   /* covers the screen */
    else {
        draw_rect(r, 0, 0, SCREEN_W, SCREEN_H, (SDL_Color){0, 0, 0, 255});
        sprite_icon(r, ICON_VIDEO, 32, SCREEN_W / 2, SCREEN_H / 2, th->display_muted);
    }
    if (!show) return;
    if (ui_console()) { media_pad_render(ctx, r, 0, 0, "Hide"); return; }
    Uint64 t1 = t0 ? prof_us() : 0;

    fs_band_key_t k;
    memset(&k, 0, sizeof(k));   /* padding too: the key is compared with memcmp */
    k.playing = pr->video_playing;
    k.pos = pr->video_pos_sec < 0 ? 0 : pr->video_pos_sec;
    k.dur = media_video_dur(-1);
    k.th = *th;
    const char *title = media_video_title(-1);
    k.title = str_hash(title);
    media_deck_item_t it[4];
    media_deck_items(0, it);
    k.deck = str_hash(it[0].value) ^ (str_hash(it[2].value) * 3u) ^ (str_hash(it[3].value) * 5u);
    const int bh = 206, by = SCREEN_H - bh;
    if (!g_band.t || g_band.r != r || g_band.bh != bh || memcmp(&g_band.k, &k, sizeof(k)) != 0) {
        if (g_band.t) SDL_DestroyTexture(g_band.t);
        SDL_BlendMode bm; SDL_GetRenderDrawBlendMode(r, &bm);
        fun_target_t sv;
        g_band.t = fun_target_begin(r, SCREEN_W, bh, th->display_bg, &sv);
        if (g_band.t) {
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            fs_band(ctx, r, &k, title, 0, bh);
            fun_target_end(r, &sv);
            SDL_SetTextureBlendMode(g_band.t, SDL_BLENDMODE_NONE);
        }
        SDL_SetRenderDrawBlendMode(r, bm);
        g_band.r = r; g_band.bh = bh; g_band.k = k;
    }
    if (g_band.t) {
        SDL_Rect dst = {0, by, SCREEN_W, bh};
        SDL_RenderCopy(r, g_band.t, NULL, &dst);
    } else fs_band(ctx, r, &k, title, by, bh);   /* no render targets: draw it directly */
    if (t1) prof_add("band", prof_us() - t1);
}

void media_hud_render(app_ctx_t *ctx, SDL_Renderer *r, int is_music) {
    int show = SDL_GetTicks() < g_mui.hud_until;   /* always auto-hides, paused too; B hides it at once */
    SDL_RenderFlush(r); Uint64 t = SDL_GetPerformanceCounter(); static double sum; static int n;
    if (ui_dots()) md_hud_render(ctx, r, is_music, show); else
    if (is_music) fs_music(ctx, r, show); else fs_video(ctx, r, show);
    SDL_RenderFlush(r); sum += (double)(SDL_GetPerformanceCounter() - t) * 1000 / (double)SDL_GetPerformanceFrequency();
    if (++n % 10 == 0) { fprintf(stderr, "viz ms %.2f style %d\n", sum / 10, (int)media_viz_style_get()); sum = 0; }
}
