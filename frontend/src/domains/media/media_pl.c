/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Playlist overlay state and input (media_pl.h); drawn by media_pl_draw.c.
 * Every edit goes to pocket-musicd, which writes the .m3u8 and bumps the list
 * generation; nothing here touches a file. */
#include "domains/media/media_pl.h"
#include "domains/media/media_browse.h"
#include "domains/media/media_session.h"
#include "core/kb.h"
#include "core/rescan.h"
#include "core/osk.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int   g_st, g_sel, g_confirm;
static char *g_src;                /* what an add adds (media_pl_add src), malloc'd */
static char  g_what[160];          /* it in words */
static int   g_single = -1;        /* one library song: picker marks playlists with it */
static char  g_name[128];          /* the playlist of the sheet (options, song row, rename, delete) */
static int   g_pos = -1;           /* song row: position in g_name */
static int   g_liked_list;         /* options for liked songs */
static int  *g_play, g_play_n;     /* options: the playlist's tracks */
static int   g_acts[6], g_nacts;
static int   g_rename, g_open_after, g_song_liked;
static int   g_back;                /* the panel B / cancel returns to (PLS_NONE = close) */
static int   g_clear;               /* the confirmation is "clear up next" */
static char  g_title[200], g_msg[160];

int media_plui_active(void) { return g_st != PLS_NONE; }

void media_plui_close(void) {
    if (g_st == PLS_NAME) osk_reset();
    g_st = g_back = PLS_NONE;
    g_rename = g_clear = 0;
    free(g_src); g_src = NULL;
    free(g_play); g_play = NULL; g_play_n = 0;
}

static void set_src(const char *src) {
    free(g_src);
    g_src = (src && src[0]) ? strdup(src) : NULL;
}

void media_plui_song(int lib_idx, const char *title, const char *playlist, int pos) {
    media_plui_close();
    int n = 0;
    const music_track_t *tr = media_session_tracks(&n);
    int ok = lib_idx >= 0 && lib_idx < n;
    g_nacts = 0;
    if (ok) { g_acts[g_nacts++] = PLA_NEXT; g_acts[g_nacts++] = PLA_QUEUE; g_acts[g_nacts++] = PLA_ADD; g_acts[g_nacts++] = PLA_LIKE; }
    if (playlist) { g_acts[g_nacts++] = PLA_MOVE; g_acts[g_nacts++] = PLA_REMOVE; }
    g_acts[g_nacts++] = PLA_RESCAN;
    if (!g_nacts) return;
    char src[32];
    snprintf(src, sizeof(src), "i:%d", lib_idx);
    set_src(ok ? src : NULL);
    g_single = ok ? lib_idx : -1;
    g_song_liked = ok ? tr[lib_idx].liked : 0;
    snprintf(g_what, sizeof(g_what), "%.150s", title && title[0] ? title : "this song");
    snprintf(g_name, sizeof(g_name), "%s", playlist ? playlist : "");
    g_pos = pos;
    g_sel = 0;
    g_st = PLS_SONG;
}

void media_plui_options(const char *playlist, const int *tracks, int n) {
    media_plui_close();
    g_liked_list = playlist == NULL;
    snprintf(g_name, sizeof(g_name), "%s", playlist ? playlist : "Liked songs");
    g_play = n > 0 ? malloc((size_t)n * sizeof(int)) : NULL;
    int lib_n = 0;
    media_session_tracks(&lib_n);
    for (int i = 0; g_play && i < n; ++i)   /* songs, and a playlist's videos (<= -2) */
        if ((tracks[i] >= 0 && tracks[i] < lib_n) || (tracks[i] <= -2 && playlist)) g_play[g_play_n++] = tracks[i];
    g_nacts = 0;
    g_acts[g_nacts++] = PLA_PLAY; g_acts[g_nacts++] = PLA_SHUFFLE;
    if (!g_liked_list) { g_acts[g_nacts++] = PLA_RENAME; g_acts[g_nacts++] = PLA_DELETE; }
    g_sel = 0;
    g_st = PLS_OPTS;
}

void media_plui_pick(const char *src, const char *what, int single) {
    media_plui_close();
    set_src(src);
    snprintf(g_what, sizeof(g_what), "%.150s", what && what[0] ? what : "this");
    g_single = single;
    g_sel = 0;
    g_st = PLS_PICK;
}

void media_plui_confirm_clear(void) {
    media_plui_close();
    g_clear = g_confirm = 1;   /* cancel is the default */
    g_st = PLS_CONFIRM;
}

static void open_name(const char *initial, const char *err) {
    osk_cfg_t c = {g_rename ? "Rename playlist" : (g_src && !strcmp(g_src, "q")) ? "Save queue as playlist" : "New playlist",
                   "Type a name", g_rename ? "Rename" : g_src && !strcmp(g_src, "q") ? "Save" : "Create",
                   0, 80, 1, 0, "Type a name first"};
    if (err) snprintf(g_msg, sizeof(g_msg), "%s", err);
    else if (g_rename) snprintf(g_msg, sizeof(g_msg), "Was %.140s", g_name);
    else if (g_src) snprintf(g_msg, sizeof(g_msg), "Adds %.150s", g_what);
    else snprintf(g_msg, sizeof(g_msg), "An empty playlist: add songs with Y in the library");
    osk_open_cfg(&c, initial, g_msg, err != NULL);
    g_st = PLS_NAME;
}

static void name_new(void) {
    char def[64];
    g_rename = 0;
    media_pl_default_name(def, sizeof(def));
    open_name(def, NULL);
}

void media_plui_name_new(const char *src, const char *what) {
    media_plui_close();
    set_src(src);
    snprintf(g_what, sizeof(g_what), "%.150s", what && what[0] ? what : "this");
    g_single = -1;
    g_open_after = src == NULL;
    name_new();
}

/* "added to x" / "added 3 songs to x" / "added again to x". */
static void toast_added(app_ctx_t *ctx, const char *name, int added, int again) {
    char t[220];
    if (added <= 0) snprintf(t, sizeof(t), "Nothing added to %.120s", name);
    else if (added == 1) snprintf(t, sizeof(t), "%s to %.150s", again ? "Added again" : "Added", name);
    else snprintf(t, sizeof(t), "Added %d songs to %.140s", added, name);
    shell_toast(ctx, t, added <= 0);
}

static void opened_player(void) { media_session_set_from_browse(1); media_session_set_browse(0); }

static void play(app_ctx_t *ctx, int shuffle) {
    if (g_play_n <= 0) { shell_toast(ctx, "Nothing to play here", 1); return; }
    if (shuffle && !media_prefs_get()->shuffle) media_shuffle_toggle();
    int start = shuffle ? (int)(SDL_GetTicks() % (unsigned)g_play_n) : 0;
    media_session_play_list_pl(g_play, g_play_n, start, g_liked_list ? -1 : media_playlist_find(g_name));
    media_plui_close();
    opened_player();
}

static void submit_name(app_ctx_t *ctx) {
    char name[128], why[96];
    snprintf(name, sizeof(name), "%s", osk_text());
    if (media_pl_name_check(name, why, sizeof(why)) != 0) { open_name(name, why); return; }
    if (g_rename) {
        if (!strcmp(name, g_name)) { media_plui_close(); return; }
        if (media_pl_rename(g_name, name, why, sizeof(why)) != 0) { open_name(name, why); return; }
        media_browse_playlist_renamed(g_name, name);
        char t[180]; snprintf(t, sizeof(t), "Renamed to %.150s", name);
        shell_toast(ctx, t, 0);
        media_plui_close();
        return;
    }
    int added = 0;
    if (media_pl_new(name, g_src, &added, why, sizeof(why)) != 0) { open_name(name, why); return; }
    if (g_src && !strcmp(g_src, "q")) { char t[180]; snprintf(t, sizeof(t), "Saved as %.150s", name); shell_toast(ctx, t, 0); }
    else if (g_src) toast_added(ctx, name, added, 0);
    else { char t[180]; snprintf(t, sizeof(t), "Created %.150s", name); shell_toast(ctx, t, 0); }
    int open_after = g_open_after;
    media_plui_close();
    if (open_after) media_browse_open_playlist(name);
}

static void pick(app_ctx_t *ctx) {
    if (g_sel == 0) { g_open_after = 0; g_back = PLS_PICK; name_new(); return; }
    const char *name = media_playlist_name(g_sel - 1);
    int k = g_sel - 1, again = media_playlist_has(k, g_single), added = 0;
    char err[96], keep[128];
    snprintf(keep, sizeof(keep), "%s", name);
    if (media_pl_add(keep, g_src, &added, err, sizeof(err)) != 0) { shell_toast(ctx, err, 1); return; }
    toast_added(ctx, keep, added, again);
    media_plui_close();
}

static void song_action(app_ctx_t *ctx, int a) {
    char t[200];
    switch (a) {
    case PLA_ADD:  g_st = PLS_PICK; g_sel = 0; g_back = PLS_SONG; return;
    case PLA_LIKE:
        g_song_liked = !g_song_liked;
        media_like_set(g_single, g_song_liked);
        media_browse_invalidate();
        shell_toast(ctx, g_song_liked ? "Added to liked songs" : "Removed from liked songs", 0);
        return;
    case PLA_MOVE: media_plui_close(); media_browse_move_start(); return;
    case PLA_NEXT:
    case PLA_QUEUE: {   /* nothing loaded: it just plays */
        int idle = !media_session_status()->title[0];
        if (media_queue_add(g_single, a == PLA_NEXT) != 0) { shell_toast(ctx, "Couldn't change up next", 1); return; }
        shell_toast(ctx, idle ? "Playing" : a == PLA_NEXT ? "Plays next" : "Added to up next", 0);
        media_plui_close();
        return;
    }
    case PLA_RESCAN:
        rescan_all();
        media_browse_invalidate();
        shell_toast(ctx, "Rescanned music library", 0);
        media_plui_close();
        return;
    default:
        if (media_pl_remove(g_name, g_pos) != 0) { shell_toast(ctx, "Couldn't save the playlist", 1); return; }
        snprintf(t, sizeof(t), "Removed from %.150s", g_name);
        shell_toast(ctx, t, 0);
        media_browse_invalidate();
        media_plui_close();
    }
}

static void opts_action(app_ctx_t *ctx, int a) {
    if (a == PLA_PLAY || a == PLA_SHUFFLE) { play(ctx, a == PLA_SHUFFLE); return; }
    if (a == PLA_RENAME) { g_rename = 1; g_back = PLS_OPTS; open_name(g_name, NULL); return; }
    g_confirm = 1;   /* delete: cancel is the default */
    g_st = PLS_CONFIRM;
}

static void confirm_action(app_ctx_t *ctx, input_action_t act) {
    int back = g_clear ? PLS_NONE : PLS_OPTS;
    if (act == ACT_LEFT || act == ACT_RIGHT) { g_confirm = act == ACT_RIGHT ? 2 : 1; return; }
    if (act == ACT_BACK || (act == ACT_CONFIRM && g_confirm != 2)) { if (back == PLS_NONE) media_plui_close(); else g_st = back; return; }
    if (act != ACT_CONFIRM) return;
    if (g_clear) {
        int bad = media_queue_clear() != 0;
        shell_toast(ctx, bad ? "Couldn't clear up next" : "Up next cleared", bad);
        media_plui_close();
        return;
    }
    char t[200];
    if (media_pl_delete(g_name) != 0) { shell_toast(ctx, "Couldn't delete the playlist", 1); g_st = PLS_OPTS; return; }
    snprintf(t, sizeof(t), "Deleted %.150s", g_name);
    shell_toast(ctx, t, 0);
    media_browse_playlist_renamed(g_name, NULL);
    media_plui_close();
}

void media_plui_on_action(app_ctx_t *ctx, input_action_t act) {
    if (g_st == PLS_NAME) {
        osk_event_t ev = osk_action(act);
        if (ev == OSK_CANCEL) { osk_reset(); if (g_back != PLS_NONE) { g_st = g_back; g_back = PLS_NONE; } else media_plui_close(); }
        else if (ev == OSK_SUBMIT) submit_name(ctx);
        return;
    }
    if (g_st == PLS_CONFIRM) { confirm_action(ctx, act); return; }
    int n = g_st == PLS_PICK ? media_playlist_count() + 1 : g_nacts;
    if (act == ACT_BACK || act == ACT_SEC) {
        if (act == ACT_BACK && g_st == PLS_PICK && g_back == PLS_SONG) { g_st = PLS_SONG; g_sel = 0; return; }
        media_plui_close();
        return;
    }
    if (act == ACT_UP) { if (g_sel > 0) g_sel--; }   /* clamps at both ends */
    else if (act == ACT_DOWN) { if (g_sel < n - 1) g_sel++; }
    else if (act == ACT_LEFT || act == ACT_L2) { g_sel -= 5; if (g_sel < 0) g_sel = 0; }
    else if (act == ACT_RIGHT || act == ACT_R2) { g_sel += 5; if (g_sel >= n) g_sel = n - 1; }
    else if (act == ACT_CONFIRM) {
        if (g_st == PLS_PICK) pick(ctx);
        else if (g_st == PLS_SONG) song_action(ctx, g_acts[g_sel]);
        else opts_action(ctx, g_acts[g_sel]);
    }
}

void media_plui_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (g_st == PLS_NONE) return;
    if (g_st == PLS_NAME) { osk_draw(ctx, r); return; }
    char meta[48] = "";
    pl_view_t v = {g_st, g_title, NULL, g_sel, g_nacts, g_acts, g_song_liked, g_single, g_confirm, g_name,
                   "Removes the playlist only. Its songs stay on the card and in your library.", "Delete playlist"};
    if (g_st == PLS_PICK) {
        snprintf(g_title, sizeof(g_title), "Add to playlist");
        v.n = media_playlist_count() + 1;
        snprintf(meta, sizeof(meta), "%d %s", v.n - 1, v.n == 2 ? "playlist" : "playlists");
        v.meta = meta;
    } else if (g_st == PLS_SONG) snprintf(g_title, sizeof(g_title), "%s", g_what);
    else if (g_st == PLS_CONFIRM && g_clear) {
        snprintf(g_title, sizeof(g_title), "Clear up next?");
        v.body = "Takes every song out of up next except the one playing. Playlists and files stay.";
        v.act = "Clear";
    } else if (g_st == PLS_CONFIRM) snprintf(g_title, sizeof(g_title), "Delete %.150s?", g_name);
    else {
        snprintf(g_title, sizeof(g_title), "%s", g_name);
        snprintf(meta, sizeof(meta), "%d %s", g_play_n, g_play_n == 1 ? "song" : "songs");
        v.meta = meta;
    }
    media_pl_draw(ctx, r, &v);
}

const char *media_plui_hint(void) {
    switch (g_st) {
    case PLS_NAME:    return osk_hint();
    case PLS_CONFIRM: return "[Left/Right] Choose  [A] Confirm  [B] Cancel";
    case PLS_PICK:    return g_sel == 0 ? "[Up/Down] Select  [A] New Playlist  [B] Close" : "[Up/Down] Select  [A] Add Here  [B] Close";
    case PLS_SONG:
    case PLS_OPTS:    return "[Up/Down] Select  [A] Choose  [B] Close";
    default:          return NULL;
    }
}
