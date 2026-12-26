/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/media/media_browse.h"
#include "domains/media/media_session.h"
#include "domains/media/media_browse_priv.h"
#include "domains/media/media_library.h"
#include "domains/media/media_pl.h"
#include "domains/media/media_ui.h"
#include "core/dev_mode.h"
#include "core/prefs.h"
#include "core/fsx.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/stat.h>

static int g_mtab = MTAB_SONGS, g_msel = 0, g_mscroll = 0;
static int g_vtab = VTAB_ALL,    g_vsel = 0, g_vscroll = 0;
static int g_drill = 0, g_drill_grp = 0, g_gsel = 0, g_gscroll = 0;
static char g_drill_name[128] = {0};
static char g_drill_k1[128], g_drill_k2[128];   /* raw tag keys of the open album / artist */
static int g_move_from = -1, g_move_at = -1;     /* move mode in the open playlist (rows) */
/* Each tab keeps its cursor, scroll and open album / artist / playlist: L1 / R1 lose nothing. */
typedef struct { int sel, scroll, drill, grp, gsel, gscroll; char name[128], k1[128], k2[128]; } tab_mem_t;
static tab_mem_t g_mmem[MTAB_COUNT];
static int       g_vmem[VTAB_COUNT][2];

/* Lists clamp at both ends (no wrap): a held D-pad never overshoots to the top. */
void mb_clamp_nav(int *sel, int *scroll, int cnt) {
    if (cnt <= 0) { *sel = 0; *scroll = 0; return; }
    if (*sel < 0) *sel = 0; else if (*sel >= cnt) *sel = cnt - 1;
    if (*sel < *scroll) *scroll = *sel;
    if (*sel >= *scroll + media_browse_rows()) *scroll = *sel - media_browse_rows() + 1;
    if (*scroll < 0) *scroll = 0;
}

char media_browse_letter(const char *title) {
    unsigned char c = (unsigned char)(title ? title[0] : 0);
    return isalpha(c) ? (char)toupper(c) : '#';
}

static void switch_tab(int is_music, int to) {
    if (!is_music) {
        g_vmem[g_vtab][0] = g_vsel; g_vmem[g_vtab][1] = g_vscroll;
        g_vtab = to; g_vsel = g_vmem[to][0]; g_vscroll = g_vmem[to][1];
        return;
    }
    tab_mem_t *o = &g_mmem[g_mtab], *n = &g_mmem[to];
    *o = (tab_mem_t){g_msel, g_mscroll, g_drill, g_drill_grp, g_gsel, g_gscroll, "", "", ""};
    str_copy(o->name, 128, g_drill_name); str_copy(o->k1, 128, g_drill_k1); str_copy(o->k2, 128, g_drill_k2);
    g_mtab = to; g_msel = n->sel; g_mscroll = n->scroll; g_drill = n->drill; g_drill_grp = n->grp;
    g_gsel = n->gsel; g_gscroll = n->gscroll;
    str_copy(g_drill_name, 128, n->name); str_copy(g_drill_k1, 128, n->k1); str_copy(g_drill_k2, 128, n->k2);
    g_move_from = g_move_at = -1;
}

/* All: the library A-Z; not finished: videos stopped part way (recent activity), newest first. */
static int build_video_map(int map[]) {
    if (g_vtab == VTAB_UNFINISHED) return media_lib_unfinished(map, POCKET_MUSIC_MAX_TRACKS);
    int cnt = media_video_count(); if (cnt > POCKET_MUSIC_MAX_TRACKS) cnt = POCKET_MUSIC_MAX_TRACKS;
    for (int i = 0; i < cnt; ++i) map[i] = i;
    return cnt;
}

void mb_opened_player(void) {   /* back from the player returns here */
    media_session_set_from_browse(1); media_session_set_browse(0);
}

void mb_step_nav(input_action_t act, int *sel, int *scr, int cnt) {
    if (act == ACT_UP) (*sel)--;
    else if (act == ACT_DOWN) (*sel)++;
    else if (act == ACT_LEFT || act == ACT_L2) *sel -= media_browse_rows();
    else if (act == ACT_RIGHT || act == ACT_R2) *sel += media_browse_rows();
    mb_clamp_nav(sel, scr, cnt);
}

/* Play the rows of a list from `sel`, skipping unavailable playlist items. */
static void play_rows(app_ctx_t *ctx, const browse_view_t *v, int sel) {
    if (sel < 0 || sel >= v->cnt) return;
    if (v->map[sel] == -1) { shell_toast(ctx, "This song is unavailable", 1); return; }
    int *ok = malloc((size_t)v->cnt * sizeof(int)), n = 0, start = 0;
    if (!ok) return;
    for (int i = 0; i < v->cnt; ++i) if (v->map[i] != -1) { if (i == sel) start = n; ok[n++] = v->map[i]; }   /* songs + videos */
    media_session_play_list_pl(ok, n, start, v->pl);
    free(ok);
    mb_opened_player();
}

/* The library indices of a group row (album, artist, liked songs, playlist), malloc'd. */
static int group_tracks(browse_view_t *v, int row, int **out) {
    char k1[128], k2[128];
    *out = malloc(sizeof(int) * POCKET_MUSIC_MAX_TRACKS);
    if (!*out) return 0;
    mb_group_keys(g_mtab, &v->groups[row], k1, k2, sizeof(k1));
    return mb_tracks(NULL, *out, g_mtab, row, k1, k2);
}

/* Y: the song sheet on a song row; add to playlist for a group or a folder entry. */
static void on_y(app_ctx_t *ctx, browse_view_t *v) {
    if (v->cnt <= 0) return;
    int sel = *v->sel, tcnt = 0;
    const music_track_t *tr = media_session_tracks(&tcnt);
    if (v->kind == BV_TRACKS) {
        int idx = v->map[sel];
        const char *t = idx >= 0 ? tr[idx].title : media_playlist_missing(v->pl, mb_row_pos(v, sel));
        media_plui_song(idx, t, v->pl >= 0 ? media_playlist_name(v->pl) : NULL, mb_row_pos(v, sel));
    } else if (v->kind == BV_GROUPS) {
        if (g_mtab == MTAB_PLAYLISTS && sel == PLG_NEW) return;
        int *idx = NULL, n = group_tracks(v, sel, &idx);
        char *src = idx ? mb_src_of(idx, n) : NULL;
        if (src) media_plui_pick(src, v->groups[sel].name, n == 1 ? idx[0] : -1);
        else shell_toast(ctx, "Nothing here to add", 1);
        free(src); free(idx);
    } else if (!media_session_connected()) shell_toast(ctx, "The music service isn't running", 1);   /* it keeps the playlists */
    else if (v->kind == BV_VIDEOS) {   /* a video goes into a playlist as a file (mixed queues) */
        char src[540];
        snprintf(src, sizeof(src), "p:%.520s", media_lib_video_path(v->map[sel]));
        media_plui_pick(src, media_video_title(v->map[sel]), -1);
    } else if (v->kind == BV_FILES && v->entries[sel].kind != FE_UP && v->cwd) {
        char full[768], src[780];
        mb_jpath(full, sizeof(full), v->cwd, v->entries[sel].name);
        snprintf(src, sizeof(src), "p:%s", full);
        if (full[0]) media_plui_pick(src, v->entries[sel].name, -1);
    }
    (void)ctx;
}

/* X on the Playlists tab: a playlist's options (on its row or inside it). */
static int on_x_playlists(browse_view_t *v) {
    if (g_mtab != MTAB_PLAYLISTS) return 0;
    if (v->kind == BV_TRACKS) { media_plui_options(v->pl >= 0 ? media_playlist_name(v->pl) : NULL, v->map, v->cnt); return 1; }
    int sel = *v->sel, *idx = NULL;
    if (sel == PLG_NEW || sel >= v->cnt) return 1;
    int n = group_tracks(v, sel, &idx);
    media_plui_options(sel == PLG_LIKED ? NULL : media_playlist_name(sel - PLG_FIRST), idx, idx ? n : 0);
    free(idx);
    return 1;
}

/* Move mode (song sheet › move): Up/Down carry the song, A puts it down, B puts it back. */
static void on_move(app_ctx_t *ctx, browse_view_t *v, input_action_t act) {
    if (act == ACT_UP || act == ACT_DOWN) {
        int at = g_move_at + (act == ACT_DOWN ? 1 : -1);
        if (at < 0 || at >= v->cnt) return;
        g_move_at = *v->sel = at;
        mb_clamp_nav(v->sel, v->scroll, v->cnt);
        media_browse_invalidate();
    } else if (act == ACT_CONFIRM || act == ACT_BACK) {
        int from = g_move_from, to = g_move_at;
        g_move_from = g_move_at = -1;
        if (act == ACT_BACK) to = from;
        else if (from != to && v->pl >= 0) {
            char name[128]; str_copy(name, sizeof(name), media_playlist_name(v->pl));
            if (media_pl_move(name, from, to) != 0) { shell_toast(ctx, "Couldn't save the playlist", 1); to = from; }
            else shell_toast(ctx, "Moved", 0);
        }
        *v->sel = to;
        media_browse_invalidate();
        mb_clamp_nav(v->sel, v->scroll, v->cnt);
    }
}

void media_browse_move_start(void) {
    browse_view_t *v = media_browse_view();
    if (v->pl < 0 || v->cnt < 2) return;
    g_move_from = g_move_at = *v->sel;
    media_browse_invalidate();
}

void media_browse_open_playlist(const char *name) {
    int k = media_playlist_find(name);
    if (k < 0) return;
    if (g_mtab != MTAB_PLAYLISTS) switch_tab(1, MTAB_PLAYLISTS);
    g_gsel = g_drill_grp = PLG_FIRST + k; g_gscroll = 0;
    str_copy(g_drill_name, sizeof(g_drill_name), media_playlist_name(k));
    g_drill = 1; g_msel = 0; g_mscroll = 0; g_move_from = -1;
    media_browse_invalidate();
}

void media_browse_playlist_renamed(const char *old, const char *to) {
    g_move_from = g_move_at = -1;
    int k = to ? media_playlist_find(to) : -1;
    if (g_mtab == MTAB_PLAYLISTS && g_drill && g_drill_grp >= PLG_FIRST && strcmp(g_drill_name, old) == 0) {
        if (to) { str_copy(g_drill_name, sizeof(g_drill_name), to); if (k >= 0) g_gsel = PLG_FIRST + k; }
        else { g_drill = 0; g_msel = g_gsel; g_mscroll = g_gscroll; }
    } else if (g_mtab == MTAB_PLAYLISTS && !g_drill && k >= 0) g_msel = PLG_FIRST + k;
    media_browse_invalidate();
}

void media_browse_on_action(app_ctx_t *ctx, input_action_t act) {
    browse_view_t *v = media_browse_view();
    int is_music = v->is_music;
    int *tab = is_music ? &g_mtab : &g_vtab, ntabs = is_music ? MTAB_COUNT : VTAB_COUNT;

    if (is_music && g_move_from >= 0) { on_move(ctx, v, act); return; }
    if (act == ACT_SEC) { on_y(ctx, v); return; }
    if (act == ACT_L1 || act == ACT_R1) {
        switch_tab(is_music, (*tab + (act == ACT_L1 ? ntabs - 1 : 1)) % ntabs);
        media_browse_invalidate();
        return;
    }
    if (v->kind == BV_FILES) { mbf_on_action(ctx, v, act); return; }
    if (act == ACT_BACK) {
        if (is_music && g_drill) { g_drill = 0; *v->sel = g_gsel; *v->scroll = g_gscroll; media_browse_invalidate(); return; }
        shell_back(ctx); return;
    }
    int tracks = (v->kind == BV_TRACKS);
    if (is_music && act == ACT_CTX && on_x_playlists(v)) return;
    if (is_music && act == ACT_CTX) {   /* random: a random row of this list (or the library) plays, the list queues */
        int tcnt = 0; media_session_tracks(&tcnt);
        if (v->kind == BV_GROUPS && v->cnt > 0) {   /* an album / artist row: shuffle that group */
            int *idx = NULL, n = group_tracks(v, *v->sel, &idx);
            if (n > 0 && !media_prefs_get()->shuffle) media_shuffle_toggle();
            if (n > 0) media_session_play_list(idx, n, (int)((unsigned)SDL_GetTicks() % (unsigned)n));
            free(idx);
            if (n <= 0) { shell_toast(ctx, "Nothing to play here", 1); return; }
        } else if (tracks && v->cnt > 0) {
            int pick = (int)((unsigned)SDL_GetTicks() % (unsigned)v->cnt);
            if (v->cnt > 1 && v->map[pick] == media_session_lib_index()) pick = (pick + 1) % v->cnt;
            play_rows(ctx, v, pick);
            return;
        } else if (tcnt > 0) {
            char cmd[32]; snprintf(cmd, sizeof(cmd), "LIBSELECT %d", (int)((unsigned)SDL_GetTicks() % (unsigned)tcnt));
            media_session_cmd(cmd);
        } else return;
        mb_opened_player();
        return;
    }
    if (v->cnt <= 0) {   /* "open files"; not while the music service is down (nothing could play) */
        if (act == ACT_CONFIRM && !v->liked_list && v->pl < 0 && (is_music ? media_session_connected() : g_vtab != VTAB_UNFINISHED))
            shell_push(ctx, DOMAIN_FILES);
        return;
    }
    if (act == ACT_CONFIRM) {
        if (is_music && !tracks && g_mtab == MTAB_PLAYLISTS && *v->sel == PLG_NEW) media_plui_name_new(NULL, NULL);
        else if (is_music && !tracks) {
            g_gsel = *v->sel; g_gscroll = *v->scroll; g_drill_grp = *v->sel;
            str_copy(g_drill_name, 128, v->groups[*v->sel].name);
            mb_group_keys(g_mtab, &v->groups[*v->sel], g_drill_k1, g_drill_k2, sizeof(g_drill_k1));
            g_drill = 1; *v->sel = 0; *v->scroll = 0;
            media_browse_invalidate();
        } else if (is_music) play_rows(ctx, v, *v->sel);
        else { media_video_select(v->map[*v->sel]); mb_opened_player(); }
        return;
    }
    if (is_music && g_mtab == MTAB_SONGS && !g_drill && (act == ACT_L2 || act == ACT_R2)) {
        int tcnt = 0; const music_track_t *tr = media_session_tracks(&tcnt);
        int cnt = v->cnt, *map = v->map, i = *v->sel;
        char cur = media_browse_letter(tr[map[i]].title);
        if (act == ACT_R2) { while (i < cnt - 1 && media_browse_letter(tr[map[i]].title) == cur) i++; }
        else {
            while (i > 0 && media_browse_letter(tr[map[i]].title) == cur) i--;
            char prev = media_browse_letter(tr[map[i]].title);
            while (i > 0 && media_browse_letter(tr[map[i - 1]].title) == prev) i--;
        }
        *v->sel = i; mb_clamp_nav(v->sel, v->scroll, cnt);
        return;
    }
    if (mb_mode(v) == ML_WALL) mw_nav(act, v->sel, v->scroll, v->cnt);
    else mb_step_nav(act, v->sel, v->scroll, v->cnt);
}

void media_browse_build(browse_view_t *v) {
    v->is_music = (media_session_tab() == MEDIA_TAB_MUSIC);
    v->tab = v->is_music ? g_mtab : g_vtab;
    v->sel = v->is_music ? &g_msel : &g_vsel;
    v->scroll = v->is_music ? &g_mscroll : &g_vscroll;
    v->pl = v->move_from = v->move_at = -1;
    if (v->is_music && g_drill && g_mtab == MTAB_PLAYLISTS && g_drill_grp >= PLG_FIRST) {   /* by name: edits re-sort */
        int k = media_playlist_find(g_drill_name);
        if (k < 0) { g_drill = 0; g_move_from = -1; g_msel = g_gsel; g_mscroll = g_gscroll; }
        else { g_drill_grp = PLG_FIRST + k; v->pl = k; v->move_from = g_move_from; v->move_at = g_move_at; }
    }
    v->drill_name = (v->is_music && g_drill) ? g_drill_name : NULL;
    v->liked_list = v->is_music && g_drill && g_mtab == MTAB_PLAYLISTS && g_drill_grp == PLG_LIKED;
    char *cwd = NULL;
    v->cwd = NULL;
    if (mbf_active(v->is_music, v->tab == (v->is_music ? (int)MTAB_FOLDERS : (int)VTAB_FOLDERS), &cwd, v->root, sizeof(v->root))) {
        v->cwd = cwd; v->kind = BV_FILES;
        v->cnt = mbf_scan(cwd, v->root, v->is_music, v->entries);
    } else if (!v->is_music) {
        v->kind = BV_VIDEOS; v->cnt = build_video_map(v->map);
    } else if (g_drill || g_mtab == MTAB_SONGS) {
        v->kind = BV_TRACKS; v->cnt = mb_tracks(v, v->map, g_mtab, g_drill_grp, g_drill_k1, g_drill_k2);
    } else {
        v->kind = BV_GROUPS; v->cnt = mb_groups(v, g_mtab);
    }
    if (mb_mode(v) == ML_WALL) mw_clamp(v->sel, v->scroll, v->cnt);
    else mb_clamp_nav(v->sel, v->scroll, v->cnt);
}
