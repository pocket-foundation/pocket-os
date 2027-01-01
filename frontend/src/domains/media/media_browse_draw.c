/* SPDX-License-Identifier: AGPL-3.0-only */
/* Media library: text tabs, then one of three layouts (mb_mode): full-width
 * rows (media_browse_rows.c) with a 2 x 14 letter rail on Songs (L2 / R2), the
 * albums wall (media_wall.c), or a details panel with the rows beside it
 * (media_page.c: an open album / artist / playlist, the video lists); under
 * them a mini display of the session. Tab content cross-slides (MO_TAB);
 * focus and scroll follow with media_list_draw. */
#include "domains/media/media_browse.h"
#include "domains/media/media_browse_priv.h"
#include "domains/media/media_library.h"
#include "domains/media/media_ui.h"
#include "domains/media/media_dots.h"
#include "core/fun.h"
#include "core/icons.h"
#include "core/sprite.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

#define LX     32

static browse_view_t g_v; /* large: keep off the stack */
static Uint32        g_built_at;

static int           g_dirty = 1;
static int           g_built_tracks = -1, g_built_gen = -1;

void media_browse_invalidate(void) { g_dirty = 1; }

/* The list is rebuilt only after an input that changes it, a music / video
 * switch, or a daemon list change (count / generation: rescan, like, queue);
 * Folders and videos also every 2 s (files copied while the screen is open: a readdir +
 * stat per entry). Never per frame, never on a plain cursor move. */
static void build(void) {
    Uint32 now = SDL_GetTicks();
    int tcnt = 0; media_session_tracks(&tcnt);
    int gen = media_session_status()->gen;
    int is_music = (media_session_tab() == MEDIA_TAB_MUSIC);
    if (!g_dirty && g_built_at && is_music == g_v.is_music && tcnt == g_built_tracks && gen == g_built_gen &&
        ((g_v.kind != BV_FILES && g_v.kind != BV_VIDEOS) || now - g_built_at < 2000u)) return;
    media_browse_build(&g_v);
    g_dirty = 0; g_built_tracks = tcnt; g_built_gen = gen;
    g_built_at = now ? now : 1u;
}

browse_view_t *media_browse_view(void) { build(); return &g_v; }

static const char *k_mtabs[MTAB_COUNT] = {"Songs", "Albums", "Artists", "Playlists", "Folders"};
static const char *k_vtabs[VTAB_COUNT] = {"All", "Folders", "Not finished"};
static const char *k_mcrumb[MTAB_COUNT] = {"Songs", "Albums", "Artists", "Playlists", "Folders"};
static const char *k_vcrumb[VTAB_COUNT] = {"All", "Folders", "Not Finished"};

static void tabs_right(char *out, size_t cap) {
    if (g_v.kind == BV_FILES) {
        const char *rel = g_v.cwd + strlen(g_v.root);
        const char *last = strrchr(g_v.cwd, '/');
        if (!rel[0]) snprintf(out, cap, "%s · %d", g_v.is_music ? "SD1 / music" : "SD1 / videos", g_v.cnt);
        else snprintf(out, cap, "%.28s · %d", last ? last + 1 : rel, g_v.cnt);
    } else if (g_v.move_from >= 0) snprintf(out, cap, "Moving \xC2\xB7 %d of %d", g_v.move_at + 1, g_v.cnt);
    else if (g_v.cnt == 0 && g_v.pl >= 0 && g_v.drill_name) snprintf(out, cap, "%.28s \xC2\xB7 0", g_v.drill_name);
    else if (g_v.cnt == 0) snprintf(out, cap, "0 %s", g_v.is_music ? "songs" : "videos");
    else if (g_v.kind == BV_TRACKS && !g_v.drill_name && media_session_lib_more() > 0)   /* over the library cap */
        snprintf(out, cap, "Showing %d of %d", g_v.cnt, g_v.cnt + media_session_lib_more());
    else if (g_v.kind == BV_TRACKS && !g_v.drill_name) snprintf(out, cap, "%d · a\xE2\x80\x93z", g_v.cnt);
    else if (g_v.drill_name) snprintf(out, cap, "%d %s", g_v.cnt, g_v.cnt == 1 ? "song" : "songs");
    else if (!g_v.is_music && g_v.tab == VTAB_ALL && media_lib_video_more() > 0)   /* over the library cap */
        snprintf(out, cap, "Showing %d of %d", g_v.cnt, g_v.cnt + media_lib_video_more());
    else if (!g_v.is_music) snprintf(out, cap, "%d %s", g_v.cnt, g_v.cnt == 1 ? "video" : "videos");
    else if (g_v.tab == MTAB_PLAYLISTS) {
        int n = media_playlist_count();
        snprintf(out, cap, "%d %s", n, n == 1 ? "playlist" : "playlists");
    }
    else {
        static const char *one[MTAB_COUNT] = {"Song", "Album", "Artist", "Playlist", "Folder"};
        snprintf(out, cap, "%d %s%s", g_v.cnt, one[g_v.tab], g_v.cnt == 1 ? "" : "s");
    }
}

static void draw_empty(SDL_Renderer *r, font_ctx_t *f, const theme_t *th) {
    int m = g_v.is_music;
    if (g_v.kind == BV_FILES)
        media_empty(r, f, th, 176, APPICON_FILES, "0 items", "This folder is empty",
                    m ? "No audio files here. Copy some, then reopen." : "No video files here. Copy some, then reopen.",
                    NULL, -1, m ? "SD1 / music · MP3 FLAC WAV OGG Opus M4A AAC" : "SD1 / videos · MKV MP4 WebM AVI MOV");
    else if (g_v.liked_list)
        media_empty(r, f, th, 176, APPICON_MUSIC, "0 tracks", "No liked songs yet",
                    "Press Y on a song, then turn on favorite.", NULL, -1, "Music / Playlists");
    else if (g_v.pl >= 0) {
        char t[160];
        snprintf(t, sizeof(t), "%.120s is empty", g_v.drill_name ? g_v.drill_name : "This playlist");
        media_empty(r, f, th, 176, APPICON_MUSIC, "0 songs", t,
                    "Press Y on a song, album, artist or folder, then add to playlist.", NULL, -1, "Music / Playlists");
    }
    else if (m && !media_session_connected())   /* the daemon is down: not an empty library */
        media_empty(r, f, th, 176, APPICON_MUSIC, NULL, "The music service isn't running",
                    "Your songs are still on the card. Restart the handheld to start it again.", NULL, -1, "SD1 / music");
    else if (m)
        media_empty(r, f, th, 176, APPICON_MUSIC, "0 tracks", "No music found",
                    "Copy audio files to the music folder on SD1.", "Open files", ICON_FILES,
                    "SD1 / music · MP3 FLAC WAV OGG Opus M4A AAC");
    else if (g_v.tab == VTAB_UNFINISHED)
        media_empty(r, f, th, 176, APPICON_VIDEO, "0 in progress", "Nothing to resume",
                    "Videos you start watching will be listed here.", NULL, -1, "SD1 / videos");
    else
        media_empty(r, f, th, 176, APPICON_VIDEO, "0 of 0 · 16 : 9", "No videos found",
                    "Copy videos to the videos folder on SD1.", "Open files", ICON_FILES,
                    "SD1 / videos · MKV MP4 WebM AVI MOV");
}

static media_list_mo_t g_mo;
static motion_t        g_tab_mo;
static int             g_last_tab = -1, g_last_music = -1;

void media_browse_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    build();
    if (ui_dots()) { md_lib_render(ctx, r, &g_v, g_v.is_music ? k_mtabs : k_vtabs, g_v.is_music ? MTAB_COUNT : VTAB_COUNT); return; }
    char right[96];
    tabs_right(right, sizeof(right));
    kb_tabs(r, f, th, LX, KB_TABS_Y, 960, g_v.is_music ? k_mtabs : k_vtabs, g_v.is_music ? MTAB_COUNT : VTAB_COUNT,
            g_v.tab, right);
    if (g_v.is_music != g_last_music) motion_set(&g_tab_mo, 0);
    else if (g_v.tab != g_last_tab) {   /* L1 / R1: the new tab's content slides in from that side */
        fun_enter_start();   /* console v5, motion on: staggered entry instead */
        motion_set(&g_tab_mo, fun_enter_active() ? 0.0f : (float)(g_v.tab > g_last_tab ? motion_dx(40) : -motion_dx(40)));
        motion_to(&g_tab_mo, 0, MO_TAB);
    }
    g_last_tab = g_v.tab; g_last_music = g_v.is_music;
    if (g_v.cnt <= 0) { draw_empty(r, f, th); return; }
    mb_layout_t L; mb_layout(&L);
    int dx = (int)motion_get(&g_tab_mo);
    int rail = (g_v.kind == BV_TRACKS && !g_v.drill_name), rail_w = ui_console() ? 80 : 76, mode = mb_mode(&g_v);
    unsigned key = (unsigned)(g_v.is_music * 64 + g_v.tab * 8 + g_v.kind) ^ media_seed(g_v.drill_name ? g_v.drill_name : "")
                   ^ media_seed(g_v.kind == BV_FILES && g_v.cwd ? g_v.cwd : "");
    int lx = LX, lw = rail ? 960 - rail_w : 960;
    if (mode == ML_WALL) mw_draw(ctx, r, &g_v, dx);
    else {
        if (mode == ML_PAGE) {
            int px, pw;
            mb_page_geo(&px, &pw, &lx, &lw);
            mp_draw(ctx, r, &g_v, px + dx, L.y, pw, L.bot - L.y);
        }
        media_list_t l = {lx + dx, L.y, lw, L.h, L.row_h, L.gap, g_v.cnt, *g_v.sel, *g_v.scroll, ui_console(), key};
        media_list_draw(ctx, r, &g_mo, &l, mb_draw_row, &g_v);
    }
    if (rail) mb_draw_rail(&g_v, r, f, th, LX + 960 - rail_w + (ui_console() ? 8 : 12) + dx, L.y, L.h);
    mb_draw_mini(r, f, th);
}

static const char *hint_raw(void) {
    if (g_v.cnt <= 0) {
        if (g_v.pl >= 0) return "[X] Playlist  [L1/R1] Tab  [B] Back";
        if (g_v.kind == BV_FILES || g_v.liked_list || (!g_v.is_music && g_v.tab == VTAB_UNFINISHED) ||
            (g_v.is_music && !media_session_connected())) return "[L1/R1] Tab  [B] Back";
        return "[A] Open Files  [L1/R1] Tab  [B] Back";
    }
    if (g_v.kind == BV_FILES) {
        int at_root = g_v.cwd && strcmp(g_v.cwd, g_v.root) == 0;   /* B leaves the library here */
        int kind = g_v.entries[*g_v.sel].kind, file = kind == FE_FILE && g_v.is_music;
        if (file) return at_root ? "[A] Play Folder  [Y] Add to Playlist  [L1/R1] Tab  [B] Back"
                                 : "[A] Play Folder  [Y] Add to Playlist  [L1/R1] Tab  [B] Up";
        if (g_v.is_music && kind == FE_UP) return "[A] Open  [L1/R1] Tab  [B] Up";
        if (g_v.is_music && kind == FE_DIR)
            return at_root ? "[A] Open  [Y] Add to Playlist  [L1/R1] Tab  [B] Back" : "[A] Open  [Y] Add to Playlist  [L1/R1] Tab  [B] Up";
        if (kind == FE_UP) return "[A] Open  [L1/R1] Tab  [B] Up";
        if (kind == FE_FILE) return at_root ? "[A] Watch  [Y] Add to Playlist  [L1/R1] Tab  [B] Back"
                                            : "[A] Watch  [Y] Add to Playlist  [L1/R1] Tab  [B] Up";
        return at_root ? "[A] Open  [Y] Add to Playlist  [L1/R1] Tab  [B] Back" : "[A] Open  [Y] Add to Playlist  [L1/R1] Tab  [B] Up";
    }
    if (!g_v.is_music) return "[A] Watch  [Y] Add to Playlist  [L1/R1] Tab  [B] Back";
    if (g_v.move_from >= 0) return "[Up/Down] Move  [A] Put Here  [B] Put Back";
    if (g_v.kind == BV_TRACKS && !g_v.drill_name) return "[A] Play  [Y] Actions  [X] Random  [L1/R1] Tab  [L2/R2] Letter  [B] Back";
    if (g_v.tab == MTAB_PLAYLISTS) {
        if (g_v.kind == BV_TRACKS) return "[A] Play  [Y] Actions  [X] Playlist  [L1/R1] Tab  [B] Back";
        return *g_v.sel == PLG_NEW ? "[A] New Playlist  [L1/R1] Tab  [B] Back"
                                   : "[A] Open  [Y] Add to Playlist  [X] Options  [L1/R1] Tab  [B] Back";
    }
    return g_v.kind == BV_TRACKS ? "[A] Play  [Y] Actions  [X] Random  [L1/R1] Tab  [B] Back"
                                 : "[A] Open  [Y] Add to Playlist  [X] Shuffle  [L1/R1] Tab  [B] Back";
}

/* B leaves the library (Home, or the screen that opened it) except inside a music group. */
const char *media_browse_hint(const app_ctx_t *ctx) {
    build();
    const char *h = ui_dots() ? md_hint(hint_raw()) : hint_raw();
    return g_v.is_music && g_v.drill_name ? h : shell_hint_home(ctx, h);
}

const char *media_browse_crumb(const app_ctx_t *ctx) {
    (void)ctx;
    static char c[160];
    build();
    int t = g_v.tab < 0 ? 0 : g_v.tab;
    if (g_v.is_music && g_v.drill_name)   /* the open album / artist / playlist names the place */
        snprintf(c, sizeof(c), "Music / %s / %.60s", k_mcrumb[t < MTAB_COUNT ? t : MTAB_COUNT - 1], g_v.drill_name);
    else if (g_v.is_music) snprintf(c, sizeof(c), "Music / %s", k_mcrumb[t < MTAB_COUNT ? t : MTAB_COUNT - 1]);
    else snprintf(c, sizeof(c), "Video / %s", k_vcrumb[t < VTAB_COUNT ? t : VTAB_COUNT - 1]);
    return c;
}

const char *media_browse_meta(const app_ctx_t *ctx) {
    (void)ctx;
    static char m[32];
    build();
    if (g_v.cnt <= 0) return ui_dots() ? "" : g_v.is_music ? "SD1 / music" : "SD1 / videos";
    snprintf(m, sizeof(m), ui_dots() ? "%d of %d" : "%d / %d", *g_v.sel + 1, g_v.cnt);
    return m;
}
