/* SPDX-License-Identifier: AGPL-3.0-only */
/* Subtitle and audio sheets: state and controller input. Track rows apply on
 * A; subtitle size / delay / position change live with Left/Right (held =
 * repeat via main_repeat, 0.1 s delay steps); B closes and remembers the
 * choices for this video. */
#include "domains/media/media_vsheet.h"
#include "domains/media/media_dots.h"
#include "core/kb.h"

#include <stdio.h>

static media_vsheet_t g_vs;

const media_vsheet_t *media_vsheet_state(void) { return &g_vs; }
int media_vsheet_active(void) { return g_vs.kind != VSHEET_NONE; }

void media_vsheet_refresh(void) {
    int type = g_vs.kind == VSHEET_AUDIO ? VIDEO_TRACK_AUDIO : VIDEO_TRACK_SUB;
    g_vs.n = video_player_tracks(type, g_vs.t, VIDEO_TRACK_MAX);
}

static int rows(void) { return g_vs.kind == VSHEET_SUBS ? 1 + g_vs.n + VS_VALUE_ROWS : g_vs.n; }
static int value_row(void) { return g_vs.kind == VSHEET_SUBS ? g_vs.sel - (1 + g_vs.n) : -1; }

static void scroll(void) {
    int vis = g_vs.kind == VSHEET_SUBS ? VS_SUB_VISIBLE : VS_AUDIO_VISIBLE;
    int list = g_vs.kind == VSHEET_SUBS ? 1 + g_vs.n : g_vs.n;
    if (g_vs.sel < list) {
        if (g_vs.sel < g_vs.top) g_vs.top = g_vs.sel;
        if (g_vs.sel >= g_vs.top + vis) g_vs.top = g_vs.sel - vis + 1;
    }
    if (g_vs.top > list - vis) g_vs.top = list - vis;
    if (g_vs.top < 0) g_vs.top = 0;
}

void media_vsheet_open(media_vsheet_kind_t kind) {
    g_vs.kind = kind;
    g_vs.sel = g_vs.top = 0;
    media_vsheet_refresh();
    for (int i = 0; i < g_vs.n; ++i)   /* start on the track in use */
        if (g_vs.t[i].selected) g_vs.sel = i + (kind == VSHEET_SUBS ? 1 : 0);
    scroll();
}

void media_vsheet_close(void) {
    if (g_vs.kind == VSHEET_NONE) return;
    g_vs.kind = VSHEET_NONE;
    video_player_tracks_commit();
}

static void adjust(int vr, int d) {
    if (vr == VS_ROW_SIZE) {
        int v = video_player_sub_size() + d;
        if (v >= 0 && v < VIDEO_SUB_SIZES) video_player_sub_size_set(v);
    } else if (vr == VS_ROW_POS) {
        int v = video_player_sub_pos() + d;
        if (v >= 0 && v < VIDEO_SUB_POSITIONS) video_player_sub_pos_set(v);
    } else if (vr == VS_ROW_DELAY) {
        video_player_sub_delay_set(video_player_sub_delay_ms() + d * 100);
    }
}

static void confirm(app_ctx_t *ctx) {
    if (g_vs.kind == VSHEET_AUDIO) {
        if (g_vs.n <= 0) return;
        const video_track_t *t = &g_vs.t[g_vs.sel];
        video_player_select_track(VIDEO_TRACK_AUDIO, t->id);
        char msg[96];
        snprintf(msg, sizeof(msg), "Audio: %s", t->label);
        shell_toast(ctx, msg, 0);
        media_vsheet_close();
        return;
    }
    int vr = value_row();
    if (vr == VS_ROW_DELAY) video_player_sub_delay_set(0);
    else if (vr == VS_ROW_SIZE) video_player_sub_size_set((video_player_sub_size() + 1) % VIDEO_SUB_SIZES);
    else if (vr == VS_ROW_POS) video_player_sub_pos_set((video_player_sub_pos() + 1) % VIDEO_SUB_POSITIONS);
    else video_player_select_track(VIDEO_TRACK_SUB, g_vs.sel == 0 ? 0 : g_vs.t[g_vs.sel - 1].id);
    media_vsheet_refresh();
}

void media_vsheet_on_action(app_ctx_t *ctx, input_action_t act) {
    if (g_vs.kind == VSHEET_NONE) return;
    media_vsheet_refresh();
    int n = rows();
    if (act == ACT_BACK || act == ACT_SEC) { media_vsheet_close(); return; }
    if (n <= 0) return;
    if (g_vs.sel >= n) g_vs.sel = n - 1;
    if (act == ACT_UP)        { if (g_vs.sel > 0) g_vs.sel--; }   /* clamps at both ends, like every media list */
    else if (act == ACT_DOWN) { if (g_vs.sel < n - 1) g_vs.sel++; }
    else if (act == ACT_CONFIRM) confirm(ctx);
    else if ((act == ACT_LEFT || act == ACT_RIGHT) && value_row() >= 0) adjust(value_row(), act == ACT_RIGHT ? +1 : -1);
    if (g_vs.kind != VSHEET_NONE) scroll();
}

const char *media_vsheet_hint(void) {
    if (g_vs.kind == VSHEET_AUDIO)
        return g_vs.n > 0 ? "[Up/Down] Select  [A] Use Track  [B] Close" : "[B] Close";
    if (g_vs.kind != VSHEET_SUBS) return NULL;
    int vr = value_row();
    if (vr == VS_ROW_DELAY) return "[Left/Right] Adjust  [A] Reset  [Up/Down] Move  [B] Close";
    if (vr >= 0) return "[Left/Right] Change  [Up/Down] Move  [B] Close";
    return g_vs.sel == 0 ? "[A] Turn Off  [Up/Down] Select  [B] Close" : "[A] Show  [Up/Down] Select  [B] Close";
}
