/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Quick music view (media_session.h, media_quick_*): what plays next and the
 * library's playlists, albums and songs in one narrow panel that another
 * screen draws over its own picture, today the in-game menu
 * (docs/ux/02-content-and-utility-apps.md §1.5). Left / Right change the list,
 * Up / Down move, A plays a song or opens a playlist / album, B steps back
 * (media_quick_on_action returns 1 once it is closed). It only chooses what
 * plays: play / pause, skip and volume stay on the host's buttons. The lists
 * are built when it opens, on a tab change and when the daemon's lists
 * change, never per frame; their buffers live only while it is open. */
#include "domains/media/media_browse_priv.h"
#include "domains/media/media_ui.h"
#include "domains/media/media_dots.h"
#include "core/icons.h"
#include "core/sprite.h"
#include "core/ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { QT_NEXT = 0, QT_PLAYLISTS, QT_ALBUMS, QT_SONGS, QT_COUNT };
static const char *const k_tab[QT_COUNT] = {"Up next", "Playlists", "Albums", "Songs"};

static struct {
    browse_view_t *v;                 /* groups, and the scratch order mb_groups needs */
    int *map, n;                      /* songs of the list shown: the songs tab or the open group */
    int gi[MAX_GROUPS], gcnt;         /* group rows shown (no "new playlist", no empty liked songs) */
    int tab, drill;                   /* drill: the open group's row, -1 = none */
    int sel[QT_COUNT], top[QT_COUNT], dsel, dtop, gen;
} q = {.drill = -1};

int media_quick_active(void) { return q.v != NULL; }

void media_quick_close(void) {
    free(q.v); free(q.map);
    q.v = NULL; q.map = NULL; q.n = q.gcnt = 0; q.drill = -1;
}

static int lib_tab(void) { return q.tab == QT_PLAYLISTS ? MTAB_PLAYLISTS : MTAB_ALBUMS; }

static void build(void) {
    q.gcnt = q.n = 0;
    q.gen = media_session_status()->gen;
    if (q.tab == QT_SONGS) q.n = mb_tracks(NULL, q.map, MTAB_SONGS, 0, "", "");
    if (q.tab != QT_PLAYLISTS && q.tab != QT_ALBUMS) { q.drill = -1; return; }
    int n = mb_groups(q.v, lib_tab());
    for (int i = 0; i < n; ++i) {
        if (q.tab == QT_PLAYLISTS && (i == PLG_NEW || (i == PLG_LIKED && q.v->groups[i].count <= 0))) continue;
        q.gi[q.gcnt++] = i;
    }
    if (q.drill >= q.gcnt) q.drill = -1;
    if (q.drill < 0) return;
    char k1[128], k2[128];
    mb_group_keys(lib_tab(), &q.v->groups[q.gi[q.drill]], k1, k2, sizeof(k1));
    q.n = mb_tracks(NULL, q.map, lib_tab(), q.gi[q.drill], k1, k2);
}

static int loaded(void) { const music_status_t *s = media_session_status(); return s->title[0] && !s->kind; }

static int count(void) {
    if (q.tab == QT_NEXT) { int n = 0; media_session_queue(&n); return n; }
    return (q.tab == QT_SONGS || q.drill >= 0) ? q.n : q.gcnt;
}
static int *cur_sel(void) { return q.drill >= 0 ? &q.dsel : &q.sel[q.tab]; }
static int *cur_top(void) { return q.drill >= 0 ? &q.dtop : &q.top[q.tab]; }

void media_quick_open(void) {
    media_quick_close();
    q.v = calloc(1, sizeof(*q.v));
    q.map = malloc(sizeof(int) * POCKET_MUSIC_MAX_TRACKS);
    if (!q.v || !q.map) { media_quick_close(); return; }
    media_session_sync();
    memset(q.sel, 0, sizeof(q.sel));
    for (int i = 0; i < QT_COUNT; ++i) q.top[i] = -1;   /* -1: centre the cursor when first shown */
    /* a song is loaded: what comes next; nothing is: straight to something to pick */
    q.tab = loaded() ? QT_NEXT : media_playlist_count() > 0 ? QT_PLAYLISTS : QT_ALBUMS;
    q.sel[QT_NEXT] = media_session_status()->index > 0 ? media_session_status()->index : 0;
    build();
}

static void play_rows(app_ctx_t *ctx, int sel) {
    if (q.map[sel] == -1) { shell_toast(ctx, "This song is unavailable", 1); return; }
    if (q.map[sel] <= -2) { shell_toast(ctx, "Videos play in the video app", 0); return; }
    int *ok = malloc((size_t)q.n * sizeof(int)), n = 0, start = 0;
    if (!ok) return;
    for (int i = 0; i < q.n; ++i) if (q.map[i] != -1) { if (i == sel) start = n; ok[n++] = q.map[i]; }
    int g = q.drill >= 0 ? q.gi[q.drill] : -1;
    media_session_play_list_pl(ok, n, start, q.tab == QT_PLAYLISTS && g >= PLG_FIRST ? g - PLG_FIRST : -1);
    free(ok);
    if (!media_session_status()->playing && loaded()) media_session_cmd("PLAY");   /* the same song, paused: play on */
}

int media_quick_on_action(app_ctx_t *ctx, input_action_t act) {
    if (!q.v) return 1;
    if (q.gen != media_session_status()->gen) build();
    if (act == ACT_BACK && q.drill >= 0) { q.drill = -1; build(); return 0; }
    if (act == ACT_BACK || act == ACT_SEC) { media_quick_close(); return 1; }
    if ((act == ACT_LEFT || act == ACT_RIGHT) && q.drill < 0) {
        int t = q.tab + (act == ACT_RIGHT ? 1 : -1);
        if (t >= 0 && t < QT_COUNT) { q.tab = t; build(); }
        return 0;
    }
    int n = count(), *s = cur_sel();
    if (*s >= n) *s = n > 0 ? n - 1 : 0;
    if (act == ACT_UP && *s > 0) --*s;
    if (act == ACT_DOWN && *s < n - 1) ++*s;
    if (act != ACT_CONFIRM || n <= 0) return 0;
    if (!media_session_connected()) { shell_toast(ctx, "The music service isn't running", 1); return 0; }
    if (q.tab == QT_NEXT) {
        const music_track_t *t = media_session_queue(NULL);
        const music_status_t *st = media_session_status();
        char cmd[32];
        if (t[*s].video) { shell_toast(ctx, "Videos play in the video app", 0); return 0; }
        snprintf(cmd, sizeof(cmd), "SELECT %d", *s);
        if (*s != st->index || !loaded()) media_session_cmd(cmd);
        else if (!st->playing) media_session_cmd("PLAY");
    } else if (q.tab != QT_SONGS && q.drill < 0) { q.drill = *s; q.dsel = 0; q.dtop = 0; build(); }
    else play_rows(ctx, *s);
    return 0;
}

const char *media_quick_hint(void) {
    if (!q.v) return "";
    if (q.drill >= 0) return "[A] Play  [B] Back  [SELECT] Music App";
    if (q.tab == QT_PLAYLISTS || q.tab == QT_ALBUMS) return "[A] Open  [</>] List  [B] Back  [SELECT] Music App";
    return "[A] Play  [</>] List  [B] Back  [SELECT] Music App";
}

/* ---- drawing ---- */

typedef struct { int con, px1, px2, row_h, gap, tab_px, tab_h, head; } ql_t;

static ql_t lay(void) {
    const ui_metrics_t *m = ui_m();
    if (!m->console) return (ql_t){0, 18, 16, 56, 0, 18, 40, 108};
    int p1 = ui_px(22), p2 = ui_px(18);
    return (ql_t){1, p1 < 26 ? p1 : 26, p2 < 22 ? p2 : 22, ui_px(72), 8, 20, 46, 122};
}

static void row_text(char *t, size_t tc, char *s, size_t sc, char *rt, size_t rc, int i, int *mark, int *thumb, int *dim) {
    int tn = 0, qn = 0;
    const music_track_t *lib = media_session_tracks(&tn), *tr = NULL;
    *mark = 0; *thumb = -2; *dim = 0; rt[0] = '\0';
    if (q.tab == QT_NEXT) {
        const music_track_t *qq = media_session_queue(&qn);
        if (i < qn) tr = &qq[i];
        *mark = loaded() && i == media_session_status()->index;
    } else if (q.tab == QT_SONGS || q.drill >= 0) {
        int li = q.map[i];
        if (li >= 0 && li < tn) { tr = &lib[li]; *mark = loaded() && li == media_session_lib_index(); }
        else {
            int g = q.gi[q.drill >= 0 ? q.drill : 0];
            const char *miss = q.tab == QT_PLAYLISTS && g >= PLG_FIRST ? media_playlist_missing(g - PLG_FIRST, i) : "";
            snprintf(t, tc, "%s", miss && miss[0] ? miss : "Unavailable");
            snprintf(s, sc, "%s", li <= -2 ? "Video" : "Unavailable");
            *dim = 1;
            return;
        }
    } else {
        const browse_group_t *g = &q.v->groups[q.gi[i]];
        snprintf(t, tc, "%s", g->name);
        if (q.tab == QT_ALBUMS) snprintf(s, sc, "%s", g->sub);
        else snprintf(s, sc, g->count == 1 ? "1 song" : "%d songs", g->count);
        if (q.tab == QT_ALBUMS) snprintf(rt, rc, "%d", g->count);
        *thumb = g->first;
        return;
    }
    if (!tr) { t[0] = s[0] = '\0'; return; }
    snprintf(t, tc, "%s", tr->title);
    snprintf(s, sc, "%s", tr->video ? "Video" : tr->artist[0] ? tr->artist : "Unknown artist");
    *dim = tr->video;
    media_fmt_short(tr->dur_sec, rt, rc);
}

static void draw_row(app_ctx_t *ctx, SDL_Renderer *r, int i, int x, int y, int w, int h, int foc, void *u) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ql_t *L = u;
    char t[160], s[140], rt[16];
    int mark, thumb, dim, cy = y + h / 2, tx = x + 56, right = x + w - 14;
    row_text(t, sizeof(t), s, sizeof(s), rt, sizeof(rt), i, &mark, &thumb, &dim);
    SDL_Color fg = dim ? kb_row_muted(th, foc) : kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
    if (thumb != -2) {   /* a playlist or an album: its cover, then a chevron */
        SDL_Texture *art = media_art_lib(r, thumb, MEDIA_ART_THUMB);
        SDL_Rect d = {x + 8, cy - 20, 40, 40};
        if (art) SDL_RenderCopy(r, art, NULL, &d);
        else { draw_rrect(r, d.x, d.y, 40, 40, 8, kb_row_focused(foc) ? th->inv_muted : th->track); sprite_icon(r, ICON_MUSIC, 22, d.x + 20, cy, mu); }
        icon_chevron_right(r, right - 4, cy, L->con ? 12 : 10, mu);
        right -= 22;
    } else if (mark) sprite_glyph(r, GLYPH_PLAY, 20, x + 28, cy, kb_row_focused(foc) ? fg : th->play);
    else {
        char n[12]; snprintf(n, sizeof(n), "%d", i + 1);
        font_draw_tnum_right(f, r, n, x + 40, kb_ty(cy, L->px2), L->px2, FONT_MEDIUM, mu);
    }
    if (rt[0]) right -= font_draw_tnum_right(f, r, rt, right, kb_ty(cy, L->px2), L->px2, FONT_MEDIUM, mu) + 12;
    int two = s[0] && h >= L->px1 + L->px2 + 16;
    font_draw_ellipsis(f, r, t, tx, two ? cy - (L->px1 + L->px2 + 4) / 2 - 2 : kb_ty(cy, L->px1), right - tx, L->px1,
                       mark ? FONT_BOLD : FONT_SEMIBOLD, fg);
    if (two) font_draw_ellipsis(f, r, s, tx, cy - (L->px1 + L->px2 + 4) / 2 + L->px1 + 3, right - tx, L->px2, FONT_REGULAR, mu);
}

/* Tabs across w: the active one inverse; the type shrinks until all four fit (console text sizes). */
static void tabs(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const ql_t *L, int x, int y, int w) {
    int px = L->tab_px + 1, pad, tot;
    do {
        --px; pad = px * 2 / 3; tot = 0;
        for (int i = 0; i < QT_COUNT; ++i) tot += font_measure(f, k_tab[i], px, FONT_SEMIBOLD) + 2 * pad;
    } while (tot > w && px > 16);
    int gap = (w - tot) / (QT_COUNT - 1);
    if (gap > 10) gap = 10;
    for (int i = 0; i < QT_COUNT; ++i) {
        int tw = font_measure(f, k_tab[i], px, FONT_SEMIBOLD) + 2 * pad, on = i == q.tab;
        if (on) draw_rrect(r, x, y, tw, L->tab_h, L->con ? L->tab_h / 2 : KB_R_KEY, th->surface_2);
        font_draw(f, r, k_tab[i], x + pad, kb_ty(y + L->tab_h / 2, px), px, on ? FONT_SEMIBOLD : FONT_MEDIUM, on ? th->text : th->muted);
        x += tw + gap;
    }
}

static void none_text(const char **pt, const char **ps) {
    const char *t, *s;
    if (!media_session_connected()) { t = "Music isn't available"; s = "The music service isn't answering. Try again in a moment."; }
    else if (q.tab == QT_NEXT) { t = "Nothing is lined up"; s = "Right: pick a playlist, an album or a song."; }
    else if (q.tab == QT_PLAYLISTS) { t = "No playlists yet"; s = "Make one in the music app (select). Right: albums and songs."; }
    else { t = "No music on the card"; s = "Copy songs to the music folder, then they show here."; }
    *pt = t; *ps = s;
}

static void empty(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const ql_t *L, SDL_Rect b) {
    const char *t, *s;
    none_text(&t, &s);
    font_draw_ellipsis(f, r, t, b.x + 4, b.y + 24, b.w - 8, L->px1 + 2, FONT_SEMIBOLD, th->text);
    font_draw_wrapped(f, r, s, b.x + 4, b.y + 24 + L->px1 + 14, b.w - 8, L->px2, L->px2 + 8, FONT_REGULAR, th->muted);
}

/* One row for the new Console UI (media_dots_card.c). */
static void dots_row(int i, md_qrow_t *w) {
    int thumb;
    row_text(w->t, sizeof(w->t), w->s, sizeof(w->s), w->v, sizeof(w->v), i, &w->live, &thumb, &w->off);
    w->go = thumb != -2;
    if (w->go) w->art = thumb >= 0 ? thumb : -2;
    else w->art = w->off ? -2 : q.tab == QT_NEXT ? md_queue_lib(i) : q.map[i];
}

static void dots_list(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect b, int n, int sel) {
    md_quick_t d = {k_tab, QT_COUNT, q.tab, n, sel, q.drill >= 0 ? q.v->groups[q.gi[q.drill]].name : NULL, "", "",
                    0x7A0000u + (unsigned)(q.tab * 4096 + q.drill + 1), dots_row};
    if (n <= 0 && q.drill >= 0) { d.none = "Nothing in it yet"; d.hint = "Add songs with Y in the music app."; }
    else if (n <= 0) none_text(&d.none, &d.hint);
    md_quick(ctx, r, b, &d);
}

void media_quick_render(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect b) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    if (!q.v) return;
    if (q.gen != media_session_status()->gen) build();
    ql_t L = lay();
    int n = count(), *s = cur_sel(), *top = cur_top(), hp = L.con ? ui_m()->heading_px : 24, cy = b.y + (L.con ? 28 : 22);
    if (*s >= n) *s = n > 0 ? n - 1 : 0;
    if (ui_dots()) { dots_list(ctx, r, b, n, *s); return; }
    char cnt[24] = "";
    if (n > 0) snprintf(cnt, sizeof(cnt), "%d / %d", *s + 1, n);
    int cw = font_draw_tnum_right(f, r, cnt, b.x + b.w - 4, kb_ty(cy, L.px2), L.px2, FONT_MEDIUM, th->muted);
    if (q.drill >= 0) {   /* an open playlist / album: its name where the tabs were */
        const browse_group_t *g = &q.v->groups[q.gi[q.drill]];
        font_draw(f, r, k_tab[q.tab], b.x + 4, kb_ty(cy, L.px2), L.px2, FONT_MEDIUM, th->muted);
        icon_chevron_left(r, b.x + 10, b.y + L.head - 14 - L.tab_h / 2, L.con ? 14 : 12, th->esc_ink);
        font_draw_ellipsis(f, r, g->name, b.x + 30, kb_ty(b.y + L.head - 14 - L.tab_h / 2, L.px1 + 2), b.w - 34, L.px1 + 2, FONT_SEMIBOLD, th->text);
    } else {
        font_draw_ellipsis(f, r, "Music", b.x + 4, kb_ty(cy, hp), b.w - cw - 24, hp, FONT_SEMIBOLD, th->text);
        tabs(r, f, th, &L, b.x, b.y + L.head - 14 - L.tab_h, b.w);
    }
    SDL_Rect lb = {b.x, b.y + L.head, b.w, b.h - L.head};
    if (n <= 0) { empty(r, f, th, &L, lb); return; }
    int rows = ui_rows_fit(lb.h, L.row_h, L.gap);
    if (*top < 0) *top = *s - rows / 2;
    ui_scroll_follow(top, *s, rows, n);
    static media_list_mo_t mo;
    media_list_t l = {lb.x, lb.y, lb.w, rows * (L.row_h + L.gap) - L.gap, L.row_h, L.gap, n, *s, *top, L.con,
                      (unsigned)(q.tab * 4096 + q.drill + 1)};
    media_list_draw(ctx, r, &mo, &l, draw_row, &L);
}
