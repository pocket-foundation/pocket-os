/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L   /* strcasecmp */
/* The details panel beside a list of the media library (docs/ux/01-media-apps.md
 * §2.1, §3.1): for an open album, artist or playlist its picture (the cover, or
 * four covers when the songs come from four albums or more), name, kind and
 * counts; for the video lists the focused video's picture (poster, else the
 * frame where it was stopped), its whole title, folder, type, size and how far
 * it was watched. The panel ends under its content. Counts are summed when the
 * list changes and the file size is read when the cursor moves, never per frame. */
#include "domains/media/media_browse_priv.h"
#include "domains/media/media_library.h"
#include "domains/media/media_ui.h"
#include "core/icons.h"
#include "core/kb_form.h"
#include "core/sprite.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

typedef struct { int pad, tpx, tlh, spx, mpx, rad; } page_px_t;

static void sizes(page_px_t *p) {
    int con = ui_console();
    p->pad = con ? 16 : 12; p->tpx = con ? ui_m()->primary_px : 22; p->tlh = p->tpx + (con ? 8 : 6);
    p->spx = con ? ui_m()->secondary_px : 18; p->mpx = con ? ui_m()->meta_px : 16; p->rad = con ? 26 : 14;
}

static void fmt_long(int sec, char *b, size_t cap) {   /* "27 min", "1 h 12 min" */
    int m = (sec + 30) / 60;
    if (m < 1) snprintf(b, cap, "%d s", sec);
    else if (m < 60) snprintf(b, cap, "%d min", m);
    else snprintf(b, cap, "%d h %02d min", m / 60, m % 60);
}

/* ---- an open album / artist / playlist ---- */

typedef struct {
    unsigned key; int gen, cnt;
    int songs, videos, secs, year, albums, pic[4], npic;
    char artist[128];
} facts_t;
static facts_t g_f = {.gen = -1};

static void facts(const browse_view_t *v) {
    int n = 0, gen = media_session_status()->gen;
    const music_track_t *tr = media_session_tracks(&n);
    unsigned key = media_seed(v->drill_name) ^ ((unsigned)v->tab << 28);
    if (g_f.key == key && g_f.gen == gen && g_f.cnt == v->cnt) return;
    memset(&g_f, 0, sizeof(g_f));
    g_f.key = key; g_f.gen = gen; g_f.cnt = v->cnt;
    int same_artist = 1, rep[64], nrep = 0;   /* one song per album, in list order */
    for (int i = 0; i < v->cnt; ++i) {
        int li = v->map[i];
        if (li <= -2) { g_f.videos++; continue; }
        if (li < 0 || li >= n) continue;
        const music_track_t *t = &tr[li];
        g_f.songs++; g_f.secs += t->dur_sec > 0 ? t->dur_sec : 0;
        if (t->year > g_f.year) g_f.year = t->year;
        if (g_f.songs == 1) snprintf(g_f.artist, sizeof(g_f.artist), "%s", mb_artist_of(t));
        else if (strcasecmp(g_f.artist, mb_artist_of(t)) != 0) same_artist = 0;
        int k = 0;
        while (k < nrep && (strcasecmp(tr[rep[k]].album, t->album) != 0 ||
                            strcasecmp(tr[rep[k]].albumartist, t->albumartist) != 0)) ++k;
        if (k == nrep && nrep < 64) rep[nrep++] = li;
    }
    g_f.albums = nrep;
    g_f.npic = nrep >= 4 ? 4 : nrep > 0 ? 1 : 0;
    for (int i = 0; i < g_f.npic; ++i) g_f.pic[i] = rep[i];
    if (!same_artist) g_f.artist[0] = '\0';
}

static void cover_at(SDL_Renderer *r, const theme_t *th, int lib_idx, int x, int y, int sz, int round) {
    SDL_Texture *art = lib_idx >= 0 ? media_art_lib(r, lib_idx, sz > 240 ? MEDIA_ART_BIG : MEDIA_ART_MID) : NULL;
    if (art && round) media_cover_tex(r, art, x, y, sz, mb_glass(th));
    else if (art) { SDL_Rect d = {x, y, sz, sz}; SDL_RenderCopy(r, art, NULL, &d); }
    else {
        if (round) draw_rrect(r, x, y, sz, sz, 10, ui_console() ? th->surface_2 : th->track);
        else draw_rect(r, x, y, sz, sz, ui_console() ? th->surface_2 : th->track);
        sprite_icon(r, ICON_MUSIC, 32, x + sz / 2, y + sz / 2, th->muted);
    }
}

static void group_panel(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const browse_view_t *v, int x, int y,
                        int w, int max_h) {
    page_px_t p; sizes(&p);
    facts(v);
    int tw = w - 2 * p.pad, nl = kb_wrap(NULL, f, v->drill_name, 0, 0, tw, p.tpx, p.tlh, 2, FONT_BOLD, th->text);
    char l1[96], l2[64] = "", kind[160];
    int items = g_f.songs + g_f.videos;
    snprintf(l1, sizeof(l1), "%d %s", items, g_f.videos ? (items == 1 ? "item" : "items") : (items == 1 ? "song" : "songs"));
    if (g_f.secs > 0) { size_t l = strlen(l1); snprintf(l1 + l, sizeof(l1) - l, " \xC2\xB7 "); fmt_long(g_f.secs, l1 + l + 4, sizeof(l1) - l - 4); }
    if (v->tab == MTAB_ALBUMS) {
        snprintf(kind, sizeof(kind), "%s", g_f.artist[0] ? g_f.artist : "Various artists");
        if (g_f.year > 0) snprintf(l2, sizeof(l2), "%d", g_f.year);
    } else if (v->tab == MTAB_ARTISTS) {
        snprintf(kind, sizeof(kind), "Artist");
        snprintf(l2, sizeof(l2), "%d %s", g_f.albums, g_f.albums == 1 ? "album" : "albums");
    } else snprintf(kind, sizeof(kind), "%s", v->liked_list ? "Your favourites" : "Playlist");
    int text_h = nl * p.tlh + p.spx + 10 + p.mpx + 8 + (l2[0] ? p.mpx + 8 : 0);
    int pic = tw;
    if (p.pad + pic + 14 + text_h + p.pad > max_h) pic = max_h - 2 * p.pad - 14 - text_h;
    if (pic < 96) pic = 96;
    int h = p.pad + pic + 14 + text_h + p.pad, px = x + (w - pic) / 2, py = y + p.pad;
    draw_rrect(r, x, y, w, h, p.rad, mb_glass(th));
    if (g_f.npic == 4) {   /* four albums or more: a 2 x 2 of the first four */
        int hs = pic / 2;
        for (int i = 0; i < 4; ++i) cover_at(r, th, g_f.pic[i], px + (i % 2) * hs, py + (i / 2) * hs, hs, 0);
        draw_ring(r, px - 8, py - 8, 2 * hs + 16, 2 * hs + 16, 18, 8, mb_glass(th));
    } else cover_at(r, th, g_f.npic ? g_f.pic[0] : -1, px, py, pic, 1);
    int ty = py + pic + 14, tx = x + p.pad;
    ty += kb_wrap(r, f, v->drill_name, tx, ty, tw, p.tpx, p.tlh, 2, FONT_BOLD, th->text) * p.tlh;
    font_draw_ellipsis(f, r, kind, tx, ty, tw, p.spx, FONT_MEDIUM, th->muted);
    ty += p.spx + 10;
    font_draw_ellipsis(f, r, l1, tx, ty, tw, p.mpx, FONT_MEDIUM, th->muted);
    if (l2[0]) font_draw_ellipsis(f, r, l2, tx, ty + p.mpx + 8, tw, p.mpx, FONT_MEDIUM, th->muted);
}

/* ---- the focused video ---- */

static void fmt_size(long long b, char *out, size_t cap) {
    if (b >= 1000LL * 1000 * 1000) snprintf(out, cap, "%.1f GB", (double)b / 1e9);
    else if (b >= 1000 * 1000) snprintf(out, cap, "%.0f MB", (double)b / 1e6);
    else snprintf(out, cap, "%.0f KB", (double)b / 1e3);
}

static void video_panel(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const browse_view_t *v, int x, int y,
                        int w, int max_h) {
    static char      s_path[512], s_size[24];
    page_px_t p; sizes(&p);
    int idx = v->map[*v->sel], prog = media_lib_video_prog(idx), dur = media_video_dur(idx);
    const char *path = media_lib_video_path(idx), *title = media_video_title(idx);
    if (strcmp(s_path, path) != 0) {   /* the cursor moved: one stat */
        struct stat st;
        snprintf(s_path, sizeof(s_path), "%s", path);
        s_size[0] = '\0';
        if (path[0] && stat(path, &st) == 0) fmt_size((long long)st.st_size, s_size, sizeof(s_size));
    }
    int tw = w - 2 * p.pad, pw = tw, ph = pw * 9 / 16;
    int nl = kb_wrap(NULL, f, title, 0, 0, tw, p.tpx, p.tlh, 3, FONT_BOLD, th->text);
    int h = p.pad + ph + 14 + nl * p.tlh + p.spx + 12 + p.mpx + 10 + p.mpx + p.pad;
    if (h > max_h) { nl = nl > 2 ? 2 : nl; h = p.pad + ph + 14 + nl * p.tlh + p.spx + 12 + p.mpx + 10 + p.mpx + p.pad; }
    draw_rrect(r, x, y, w, h, p.rad, mb_glass(th));
    mb_video_pic(r, th, path, x + p.pad, y + p.pad, pw, ph, prog, mb_glass(th));
    int tx = x + p.pad, ty = y + p.pad + ph + 14;
    ty += kb_wrap(r, f, title, tx, ty, tw, p.tpx, p.tlh, nl, FONT_BOLD, th->text) * p.tlh;
    char low[160], l1[64], l2[64] = "";
    kb_copy(low, sizeof(low), media_video_meta(idx));
    font_draw_ellipsis(f, r, low, tx, ty, tw, p.spx, FONT_MEDIUM, th->muted);
    ty += p.spx + 12;
    int playing = media_session_video_active() && idx == media_prefs_get()->video_idx && !media_session_now_stopped();
    if (playing) snprintf(l1, sizeof(l1), "%s", media_session_now_playing() ? "Playing now" : "Paused");
    else if (prog > 0) snprintf(l1, sizeof(l1), "Watched %d%%", prog / 10 > 0 ? prog / 10 : 1);
    else snprintf(l1, sizeof(l1), "Not started");
    font_draw_ellipsis(f, r, l1, tx, ty, tw, p.mpx, FONT_SEMIBOLD, (playing || prog > 0) ? th->text : th->muted);
    if (dur > 0) { media_fmt_short(dur, l2, sizeof(l2)); }
    if (s_size[0]) { size_t l = strlen(l2); snprintf(l2 + l, sizeof(l2) - l, "%s%s", l ? " \xC2\xB7 " : "", s_size); }
    if (l2[0]) font_draw_ellipsis(f, r, l2, tx, ty + p.mpx + 10, tw, p.mpx, FONT_MEDIUM, th->muted);
}

void mp_draw(app_ctx_t *ctx, SDL_Renderer *r, const browse_view_t *v, int x, int y, int w, int max_h) {
    if (v->cnt <= 0) return;
    if (v->kind == BV_VIDEOS) video_panel(r, app_font(ctx), app_theme(ctx), v, x, y, w, max_h);
    else if (v->drill_name) group_panel(r, app_font(ctx), app_theme(ctx), v, x, y, w, max_h);
}
