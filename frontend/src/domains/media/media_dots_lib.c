/* SPDX-License-Identifier: AGPL-3.0-only */
/* The music and video library of the new Console UI: words as tabs, the tile about the chosen thing at the left
 * (media_dots_side.c), rows with a dotted line between them and the letters or numbers at the right edge. */
#include "domains/media/media_dots.h"
#include "domains/media/media_library.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

#define LX 326
#define LY  74
#define LW 646

typedef struct { int x, w, row, gap; } geo_t;

static geo_t geo(const browse_view_t *v) {
    if (v->kind == BV_VIDEOS) return (geo_t){522, 490, 87, 3};
    if (v->kind == BV_FILES && !v->is_music) return (geo_t){522, 490, 70, 3};
    if (v->kind == BV_TRACKS) return (geo_t){LX, LW, v->tab == MTAB_ALBUMS && v->drill_name ? 70 : 74, 3};
    return (geo_t){LX, LW, 66, 3};
}

static int g_rows = 8;
int md_rows(void) { return g_rows; }

static void cat_live(char *out, size_t cap, int playing, const char *rest) {
    if (playing) snprintf(out, cap, "%s \xC2\xB7 %s", md_state(1), rest);
    else snprintf(out, cap, "%s", rest);
}

static void track_row(const dk_t *k, const browse_view_t *v, int i, SDL_Rect q, int foc, int last) {
    int n = 0, li = v->map[i], album = v->tab == MTAB_ALBUMS && v->drill_name;
    const music_track_t *tr = media_session_tracks(&n);
    char label[200], sub[300], rest[280], val[24] = "";
    dk_row_t w = {.label = label, .sub = sub, .value = val, .art_w = album ? 0 : 60};
    SDL_Rect p = {q.x + 10, q.y + (q.h - 60) / 2, 60, 60};
    SDL_Color behind = kb_row_focused(foc) ? k->th->inv_fill : k->th->bg;
    int num = (v->tab == MTAB_PLAYLISTS && v->drill_name);
    if (li < 0 || li >= n) {   /* a playlist's video, or a file that is gone */
        int vid = li <= -2;
        snprintf(label, sizeof(label), "%s", media_playlist_missing(v->pl, mb_row_pos(v, i)));
        snprintf(sub, sizeof(sub), "%d \xC2\xB7 %s", i + 1, vid ? "Video" : "Unavailable, file not found");
        w.off = !vid;
        if (v->move_from >= 0 && i == v->move_at) snprintf(val, sizeof(val), "Moving");
        dk_row(k, q, &w, foc, last);
        md_plate(k, vid ? "tv" : "note", p, 8, behind);
        return;
    }
    const music_track_t *t = &tr[li];
    int playing = li == media_session_lib_index() && media_session_status()->title[0];
    snprintf(label, sizeof(label), "%s", t->title[0] ? t->title : "Untitled");
    if (album) {   /* the tile names the album's artist: only a guest is news here */
        const char *who = mb_artist_of(t);
        int no = t->track > 0 ? t->track : i + 1;
        if (t->artist[0] && strcmp(t->artist, who) != 0) snprintf(rest, sizeof(rest), "Song %d \xC2\xB7 %s", no, t->artist);
        else snprintf(rest, sizeof(rest), "Song %d", no);
    } else if (v->tab == MTAB_ARTISTS && v->drill_name) snprintf(rest, sizeof(rest), "%s", t->album[0] ? t->album : "Unknown album");
    else if (num) snprintf(rest, sizeof(rest), "%d \xC2\xB7 %s", i + 1, t->artist[0] ? t->artist : "Unknown artist");
    else snprintf(rest, sizeof(rest), "%s", t->artist[0] ? t->artist : "Unknown artist");
    cat_live(sub, sizeof(sub), playing, rest);
    if (v->move_from >= 0 && i == v->move_at) snprintf(val, sizeof(val), "Moving");
    else if (t->dur_sec > 0) media_fmt_short(t->dur_sec, val, sizeof(val));
    w.live = playing;
    dk_row(k, q, &w, foc, last);
    if (!album) md_cover(k, li, p, 8, behind);
}

static void video_row(const dk_t *k, const browse_view_t *v, int i, SDL_Rect q, int foc, int last) {
    int idx = v->map[i], on = kb_row_focused(foc), x = q.x + 146, right = q.x + q.w - 18, px = ui_px(21), vp = ui_px(18), cy = q.y + q.h / 2;
    int live = media_session_video_active() && idx == media_prefs_get()->video_idx, prog = media_lib_video_prog(idx), dur = media_video_dur(idx);
    SDL_Rect p = {q.x + 8, q.y + 7, 124, 74};
    char t[24] = "";
    dk_plate(k, q, x, foc, last);
    md_video(k, media_lib_video_path(idx), p, 10, on ? k->th->inv_fill : k->th->bg);
    if (dur > 0) media_fmt_short(dur, t, sizeof(t));
    if (t[0]) {
        int w = font_measure(k->f, t, vp, FONT_MONO);
        font_draw(k->f, k->r, t, right - w, kb_ty(live || prog > 0 ? cy - 13 : cy, vp), vp, FONT_MONO, kb_row_muted(k->th, foc));
        if (live) dots_pic(k->r, "bars", right, cy + 16, 2.3f, DOTS_LIVE, DOTS_RIGHT);
        else if (prog > 0) dots_field(k->r, right - 66, cy + 10, 11, 1, prog * 11 / 1000 > 0 ? prog * 11 / 1000 : 1, 6.0f, 0.8f, kb_row_fg(k->th, foc), on ? DOTS_FOC_OFF : k->th->track);
        right -= (w > 66 ? w : 66) + 14;
    }
    int lh = px * 116 / 100, max = (q.h - 6) / lh, n = kb_wrap(NULL, k->f, media_video_title(idx), 0, 0, right - x, px, lh, max, FONT_SEMIBOLD, k->th->text);
    kb_wrap(k->r, k->f, media_video_title(idx), x, cy - n * lh / 2, right - x, px, lh, max, FONT_SEMIBOLD, kb_row_fg(k->th, foc));
}

static void other_row(const dk_t *k, const browse_view_t *v, int i, SDL_Rect q, int foc, int last) {
    char label[256], val[48] = "";
    dk_row_t w = {.label = label, .value = val};
    if (v->kind == BV_GROUPS) {
        const browse_group_t *g = &v->groups[i];
        snprintf(label, sizeof(label), "%s", g->name);
        if (g->count >= 0) snprintf(val, sizeof(val), "%d %s", g->count, g->count == 1 ? "song" : "songs");
        if (v->tab == MTAB_PLAYLISTS) w.pic = i == PLG_NEW ? "" : i == PLG_LIKED ? "heart" : "note";
    } else {
        const fentry_t *e = &v->entries[i];
        char *dot;
        snprintf(label, sizeof(label), "%s", e->kind == FE_UP ? "Parent folder" : e->name);
        w.pic = e->kind != FE_FILE ? "folder" : v->is_music ? "note" : "tv";
        w.go = e->kind == FE_DIR;
        if (e->kind == FE_FILE && (dot = strrchr(label, '.')) && dot != label) { kb_upper(val, sizeof(val), dot + 1); *dot = '\0'; }
    }
    dk_row(k, q, &w, foc, last);
    if (w.pic && !w.pic[0]) md_plus(k, q.x + 38, q.y + q.h / 2, 2.3f, kb_row_fg(k->th, foc));
}

/* The letters that have something, or every 5th, 10th... number of a list in its own order. */
static void rail(const dk_t *k, const browse_view_t *v) {
    static char num[24][8];
    static const char LET[27][2] = {"A","B","C","D","E","F","G","H","I","J","K","L","M","N","O","P","Q","R","S","T","U","V","W","X","Y","Z","#"};
    const char *names[32];
    int n = 0, cur = 0, sel = *v->sel;
    if (v->cnt <= 8 || v->kind == BV_FILES || v->kind == BV_VIDEOS || (v->kind == BV_GROUPS && v->tab == MTAB_PLAYLISTS)) return;
    if (v->drill_name) {
        static const int STEP[] = {1, 5, 10, 25, 50, 100, 250, 500, 1000};
        int s = 0;
        while (s < 8 && v->cnt / STEP[s] > 12) ++s;
        for (int at = 1; at <= v->cnt && n < 24; at = at == 1 && STEP[s] > 1 ? STEP[s] : at + STEP[s]) {
            snprintf(num[n], sizeof(num[n]), "%d", at);
            if (sel + 1 >= at) cur = n;
            names[n] = num[n]; ++n;
        }
    } else {
        int tn = 0, has[27] = {0}, here = 0;
        const music_track_t *tr = media_session_tracks(&tn);
        for (int i = 0; i < v->cnt; ++i) {
            char c = media_browse_letter(v->kind == BV_GROUPS ? v->groups[i].name : v->map[i] >= 0 && v->map[i] < tn ? tr[v->map[i]].title : "");
            int at = c == '#' ? 26 : c - 'A';
            has[at] = 1;
            if (i == sel) here = at;
        }
        for (int i = 0; i < 27; ++i) if (has[i]) { if (i == here) cur = n; names[n++] = LET[i]; }
    }
    dk_rail(k, names, n, cur, 78, 692);
}

static void rows(const dk_t *k, const browse_view_t *v) {
    static md_scroll_t sc;
    geo_t g = geo(v);
    int pitch = g.row + g.gap, view = DK_BOT - LY, sel = *v->sel;
    unsigned key = (unsigned)(v->is_music * 64 + v->tab * 8 + v->kind + 1) ^ media_seed(v->drill_name ? v->drill_name : "") ^ media_seed(v->kind == BV_FILES && v->cwd ? v->cwd : "");
    int sy = md_scroll(&sc, key, sel, v->cnt, pitch, view);
    g_rows = view / pitch;
    SDL_Rect old, clip = {g.x, LY, SCREEN_W - g.x, view};
    SDL_bool had = SDL_RenderIsClipEnabled(k->r);
    SDL_RenderGetClipRect(k->r, &old);
    if (had) SDL_IntersectRect(&old, &clip, &clip);
    SDL_RenderSetClipRect(k->r, &clip);
    for (int i = sy / pitch; i < v->cnt && i * pitch - sy < view; ++i) {
        SDL_Rect q = {g.x, LY + i * pitch - sy, g.w, g.row};
        int foc = i == sel, last = i == v->cnt - 1;
        if (sy % pitch == 0 && q.y + q.h > DK_BOT) break;   /* at rest: whole rows */
        if (v->kind == BV_TRACKS) track_row(k, v, i, q, foc, last);
        else if (v->kind == BV_VIDEOS) video_row(k, v, i, q, foc, last);
        else other_row(k, v, i, q, foc, last);
    }
    SDL_RenderSetClipRect(k->r, had ? &old : NULL);
}

static void empty(const dk_t *k, const browse_view_t *v) {
    const SDL_Rect q = {6, 70, 1012, 628};
    char t[160];
    if (v->kind == BV_FILES) dk_empty(k, q, "folder", "This folder is empty", v->is_music ? "Copy some songs here, then open it again." : "Copy some videos here, then open it again.");
    else if (v->liked_list) dk_empty(k, q, "heart", "No liked songs yet", "Press Y on a song and choose Favorite. It waits for you here.");
    else if (v->pl >= 0) {
        snprintf(t, sizeof(t), "%.100s: press Y on a song, an album, an artist or a folder, then choose Add to playlist.", v->drill_name ? v->drill_name : "This playlist");
        dk_empty(k, q, "tape", "Nothing in it yet", t);
    } else if (v->is_music && !media_session_connected())
        dk_empty(k, q, "music", "Music isn't running", "Your songs are still on the card. Restart the handheld to start the music service again.");
    else if (v->is_music) dk_empty(k, q, "music", "No music found", "Copy songs to the music folder on SD1. MP3, FLAC, WAV, OGG, Opus, M4A and AAC all play.");
    else if (v->tab == VTAB_UNFINISHED) dk_empty(k, q, "video", "Nothing to resume", "Videos you start watching wait here until you have seen the end.");
    else dk_empty(k, q, "video", "No videos found", "Copy videos to the videos folder on SD1. MKV, MP4, WebM, AVI and MOV all play.");
}

void md_lib_render(app_ctx_t *ctx, SDL_Renderer *r, browse_view_t *v, const char *const *tabs, int ntabs) {
    dk_t k = md_kit(ctx, r);
    dk_tabs(&k, tabs, ntabs, v->tab);
    if (v->cnt <= 0) { empty(&k, v); return; }
    if (v->kind == BV_VIDEOS || (v->kind == BV_FILES && !v->is_music)) md_side_video(&k, v); else md_side(&k, v);
    if (mb_mode(v) == ML_WALL) { g_rows = 3; md_wall(&k, v); } else rows(&k, v);
    rail(&k, v);
}

const char *md_hint(const char *h) {
    static char b[240];
    const char *tab = strstr(h, "[L1/R1] Tab  "), *title = media_session_now_title();
    int cut = tab ? (int)(tab - h) : (int)strlen(h);
    snprintf(b, sizeof(b), "%.*s%s", cut, h, tab ? tab + 13 : "");
    char *back = strstr(b, "[B] ");
    if (back && title && title[0]) {
        char rest[80];
        snprintf(rest, sizeof(rest), "%s", back);
        snprintf(back, sizeof(b) - (size_t)(back - b), "[SELECT] Player  %s", rest);
    }
    return b;
}
