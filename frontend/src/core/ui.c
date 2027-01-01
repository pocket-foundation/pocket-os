/* SPDX-License-Identifier: AGPL-3.0-only */
/* Interface metrics (core/ui.h). Recomputed only when ui_mode / ui_text
 * change, so ui_m() is a pointer read per call. */
#include "core/ui.h"
#include "core/prefs.h"
#include "core/types.h"

#include <ctype.h>
#include <stdio.h>

static const ui_metrics_t MODERN = {
    .console = 0,
    .topbar_h = 70, .hintbar_h = 62,
    .band_title_px = 28, .band_crumb_px = 18, .band_status_px = 18,
    .display_px = 40, .title_px = 26, .heading_px = 22, .primary_px = 20, .secondary_px = 18, .meta_px = 16,
    .row_h = 64, .row_h_sm = 56, .row_gap = 8, .row_r = 14, .row_pad = 20,
    .icon_tile = 40, .icon_px = 24, .margin = 32,
    .key_h = 56, .key_r = 12, .key_px = 20,
    .toggle_w = 56, .toggle_h = 30,
    .tabs_h = 44, .tab_px = 20, .section_px = 16,
    .keycap_h = 36, .keycap_px = 16, .hint_px = 18, .hint_meta_px = 16,
    .sheet_row_h = 60, .panel_r = 22,
};

/* Roomy, standard text size (docs/pocketos-v4-large-mock.html §04). */
static const ui_metrics_t CONSOLE = {
    .console = 1,
    .topbar_h = 76, .hintbar_h = 72,
    .band_title_px = 32, .band_crumb_px = 22, .band_status_px = 22,
    .display_px = 52, .title_px = 38, .heading_px = 32, .primary_px = 26, .secondary_px = 22, .meta_px = 18,
    .row_h = 104, .row_h_sm = 88, .row_gap = 12, .row_r = 26, .row_pad = 24,
    .icon_tile = 64, .icon_px = 32, .margin = 32,
    .key_h = 84, .key_r = 26, .key_px = 26,
    .toggle_w = 88, .toggle_h = 50,
    .tabs_h = 56, .tab_px = 22, .section_px = 18,
    .keycap_h = 42, .keycap_px = 18, .hint_px = 22, .hint_meta_px = 18,
    .sheet_row_h = 88, .panel_r = 32,
};

static ui_metrics_t g_m;
static int g_key = -1;

static int scale(int px, int k100) { return (px * k100 + 50) / 100; }

int ui_swap_ab(void) { return prefs_get()->swap_ab; }

const char *ui_ab(const char *text) {
    static char b[4][128];
    static int at;
    if (!ui_swap_ab()) return text;
    char *o = b[at++ & 3];
    snprintf(o, sizeof(b[0]), "%s", text);
    for (char *p = o; *p; ++p) {
        if ((*p != 'A' && *p != 'B') || isalnum((unsigned char)p[1]) || (p > o && isalnum((unsigned char)p[-1]))) continue;
        *p = *p == 'A' ? 'B' : 'A';
    }
    return o;
}

int ui_light(void) { return ui_dots() && prefs_get()->ui_light; }
int ui_dots(void) { const sys_prefs_t *p = prefs_get(); return p->ui_look && p->ui_mode != 1; }

ui_mode_t ui_mode(void) { return prefs_get()->ui_mode == 1 ? UI_MODERN : UI_CONSOLE; }

const ui_metrics_t *ui_m(void) {
    const sys_prefs_t *p = prefs_get();
    int key = p->ui_mode * 8 + p->ui_look * 4 + p->ui_text;
    if (key == g_key) return &g_m;
    g_key = key;
    if (p->ui_mode == 1) { g_m = MODERN; return &g_m; }
    g_m = CONSOLE;
    if (p->ui_look) {   /* a shallower band of quiet chips, rows without plates */
        g_m.hintbar_h = 64; g_m.keycap_h = 36; g_m.keycap_px = 17; g_m.hint_px = 20; g_m.row_r = 16; g_m.key_r = 18; g_m.panel_r = 26;
    }
    static const int K[3] = {100, 115, 130};
    int k = K[p->ui_text >= 0 && p->ui_text <= 2 ? p->ui_text : 0];
    if (k != 100) {   /* type and row heights grow; bands, margins and pictures stay */
        int *t[] = {&g_m.band_title_px, &g_m.band_crumb_px, &g_m.display_px, &g_m.title_px, &g_m.heading_px,
                    &g_m.primary_px, &g_m.secondary_px, &g_m.meta_px, &g_m.row_h, &g_m.row_h_sm, &g_m.key_h,
                    &g_m.key_px, &g_m.tabs_h, &g_m.tab_px, &g_m.section_px, &g_m.hint_px, &g_m.sheet_row_h};
        for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); ++i) *t[i] = scale(*t[i], k);
    }
    return &g_m;
}

int ui_px(int px) {
    const sys_prefs_t *p = prefs_get();
    if (p->ui_mode == 1) return px;
    static const int K[3] = {100, 115, 130};
    return scale(px, K[p->ui_text >= 0 && p->ui_text <= 2 ? p->ui_text : 0]);
}

int ui_rows_fit(int h, int row_h, int gap) {
    int n = (h + gap) / (row_h + gap);
    return n < 1 ? 1 : n;
}

void ui_scroll_follow(int *first, int sel, int visible, int count) {
    if (visible < 1) visible = 1;
    if (sel < *first) *first = sel;
    else if (sel >= *first + visible) *first = sel - visible + 1;
    int max = count - visible;
    if (*first > max) *first = max;
    if (*first < 0) *first = 0;
}

int ui_list_nav(input_action_t act, int *sel, int count, int page) {
    int d = act == ACT_UP ? -1 : act == ACT_DOWN ? 1 : act == ACT_LEFT || act == ACT_L2 ? -page : act == ACT_RIGHT || act == ACT_R2 ? page : 0;
    if (!d) return 0;
    *sel += d;
    if (*sel >= count) *sel = count - 1;
    if (*sel < 0) *sel = 0;
    return 1;
}

int ui_topbar_h(void)  { return ui_m()->topbar_h; }
int ui_hintbar_h(void) { return ui_m()->hintbar_h; }
