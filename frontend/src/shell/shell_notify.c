/* SPDX-License-Identifier: AGPL-3.0-only */
/* Notifications and do not disturb (REQ §5.9). Every toast passes through
 * notify_filter(): a toast within 1.5 s of a button press is feedback to that
 * press and always shows. Anything else is a notification: it is kept in a
 * short history (Control Center > do not disturb > START) and, with do not disturb on, it
 * stays silent unless it is critical (errors, low battery). */
#define _POSIX_C_SOURCE 200809L   /* localtime_r */
#include "shell/shell_dots.h"
#include "core/ui.h"
#include "core/clock.h"
#include "core/dev_mode.h"
#include "core/kb.h"
#include "core/prefs.h"
#include "core/sprite.h"
#include "core/sys_hw.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define NOTE_MAX 10
#define FEEDBACK_MS 1500u
#define ROW_H 64
#define ROWS_VISIBLE 7

typedef struct { char msg[96]; time_t wall; Uint32 ms; int err, quiet; } note_t;
static note_t g_notes[NOTE_MAX];   /* ring, newest at g_head - 1 */
static int    g_head, g_count;
static int    g_first;          /* first visible row (edge scrolling) */

static const note_t *note_at(int i) {   /* 0 = newest */
    return &g_notes[(g_head - 1 - i + 2 * NOTE_MAX) % NOTE_MAX];
}

/* POCKETOS_FAKE_NOTES=<n> (snapshot mode only): seed n quiet notes to test the list. */
static void fake_seed(void) {
    static int done;
    if (done || !dev_snapshot_active()) return;
    done = 1;
    const char *e = getenv("POCKETOS_FAKE_NOTES");
    int n = e ? atoi(e) : 0;
    for (int i = 0; i < n && i < NOTE_MAX; ++i) {
        note_t *t = &g_notes[g_head];
        snprintf(t->msg, sizeof(t->msg), "Test notification %d", n - i);
        t->wall = 0; t->ms = SDL_GetTicks(); t->err = 0; t->quiet = 1;
        g_head = (g_head + 1) % NOTE_MAX;
        if (g_count < NOTE_MAX) g_count++;
    }
}

int notify_count(void) { fake_seed(); return g_count; }

int notify_filter(app_ctx_t *ctx, const char *msg, int is_error) {
    int feedback = ctx->last_input_ms && SDL_GetTicks() - ctx->last_input_ms < FEEDBACK_MS;
    if (feedback && !is_error) return 1;
    int quiet = prefs_get()->dnd && !feedback && !is_error;
    note_t *n = &g_notes[g_head];
    snprintf(n->msg, sizeof(n->msg), "%s", msg);
    n->wall = clock_valid() ? clock_now() : 0;
    n->ms = SDL_GetTicks();
    n->err = is_error;
    n->quiet = quiet;
    g_head = (g_head + 1) % NOTE_MAX;
    if (g_count < NOTE_MAX) g_count++;
    return !quiet;
}

void notify_toggle_dnd(app_ctx_t *ctx) {
    sys_prefs_t p = *prefs_get();
    p.dnd = !p.dnd;
    sys_hw_prefs_save(&p);
    shell_toast(ctx, p.dnd ? "Do not disturb on" : "Do not disturb off", 0);
}

const char *notify_hint(void) {
    return g_count ? "[Up/Down] Scroll  [Y] Clear  [B] Back" : "[B] Back";
}

void notify_action(app_ctx_t *ctx, input_action_t act) {
    fake_seed();
    if (!ui_list_nav(act, &ctx->notif_sel, g_count, 5) && act == ACT_SEC && g_count) { g_count = 0; g_head = 0; ctx->notif_sel = 0; }
}

static void when(const note_t *n, char *out, size_t cap) {
    if (n->wall) {
        struct tm tmv;
        time_t t = n->wall;
        localtime_r(&t, &tmv);
        char hm[16];
        if (prefs_get()->time_24h) strftime(hm, sizeof(hm), "%H:%M", &tmv);
        else { strftime(hm, sizeof(hm), "%I:%M %p", &tmv); if (hm[0] == '0') memmove(hm, hm + 1, strlen(hm)); }
        kb_copy(out, cap, hm);
        return;
    }
    Uint32 m = (SDL_GetTicks() - n->ms) / 60000u;
    if (m == 0) snprintf(out, cap, "Just now");
    else snprintf(out, cap, "%u min ago", (unsigned)m);
}

const char *notify_at(int i, char *w, size_t cap, int *err, int *quiet) {
    const note_t *n = note_at(i);
    when(n, w, cap);
    *err = n->err; *quiet = n->quiet;
    return n->msg;
}

/* Console ui: the same list in the wide Control Center panel, 84 px rows. */
static void con_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    const ui_metrics_t *m = ui_m();
    font_ctx_t *f = ctx->font;
    SDL_Rect p = cc_panel_rect();
    int x = p.x + 22, w = p.w - 44, top = p.y + 80, rh = m->row_h_sm, gap = m->row_gap;
    font_draw(f, r, "notifications", x + 4, kb_ty(p.y + 40, m->heading_px), m->heading_px, FONT_SEMIBOLD, th->text);
    font_draw_right(f, r, prefs_get()->dnd ? "Do not disturb on" : "Do not disturb off", x + w - 4,
                    kb_ty(p.y + 40, m->secondary_px), m->secondary_px, FONT_MEDIUM, th->muted);
    if (!g_count) {
        int cx = p.x + p.w / 2, cy = p.y + p.h / 2;
        draw_rrect(r, cx - 52, cy - 130, 104, 104, 30, th->surface);
        sprite_icon(r, ICON_DND, 32, cx, cy - 78, th->text);
        font_draw_center(f, r, "No notifications", cx, kb_ty(cy + 14, m->heading_px), m->heading_px, FONT_SEMIBOLD, th->text);
        font_draw_center(f, r, "Alerts that arrive while you are busy are kept here", cx, kb_ty(cy + 60, m->secondary_px),
                         m->secondary_px, FONT_MEDIUM, th->muted);
        return;
    }
    int vis = ui_rows_fit(p.y + p.h - 56 - top, rh, gap);
    ui_scroll_follow(&g_first, ctx->notif_sel, vis, g_count);
    int first = g_first;
    for (int i = first; i < g_count && i < first + vis; ++i) {
        const note_t *n = note_at(i);
        int y = top + (i - first) * (rh + gap), foc = i == ctx->notif_sel, cy = y + rh / 2;
        kb_row(r, th, x, y, w, rh, foc);
        kb_marker(r, x + 24, cy - 9, 18, n->err ? th->danger : (n->quiet ? th->control : th->accent));
        char t[24];
        when(n, t, sizeof(t));
        int tw = font_draw_right(f, r, t, x + w - 24, kb_ty(cy, m->meta_px), m->meta_px, FONT_MEDIUM, kb_row_muted(th, foc));
        font_draw_ellipsis(f, r, n->msg, x + 60, kb_ty(cy, m->primary_px), w - 60 - tw - 44, m->primary_px, FONT_MEDIUM,
                           n->err && !kb_row_focused(foc) ? th->danger_ink : kb_row_fg(th, foc));
    }
    char foot[48];
    snprintf(foot, sizeof(foot), "%d of %d", ctx->notif_sel + 1, g_count);
    font_draw_tnum_right(f, r, foot, x + w - 4, kb_ty(p.y + p.h - 32, m->meta_px), m->meta_px, FONT_MEDIUM, th->muted);
}

void notify_render(app_ctx_t *ctx, SDL_Renderer *r) {
    fake_seed();
    if (ui_console()) { con_render(ctx, r); return; }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = ctx->font;
    int x = CC_PX + 26, w = CC_PW - 52;
    font_draw(f, r, "notifications", x, kb_ty(CC_PY + 32, 24), 24, FONT_SEMIBOLD, th->text);
    font_draw_right(f, r, prefs_get()->dnd ? "Do not disturb on" : "Do not disturb off", x + w,
                    kb_ty(CC_PY + 32, 18), 18, FONT_MEDIUM, th->muted);
    if (!g_count) {
        sprite_icon(r, ICON_DND, 36, CC_PX + CC_PW / 2, CC_PY + 250, th->muted);
        font_draw_center(f, r, "No notifications", CC_PX + CC_PW / 2, kb_ty(CC_PY + 300, 22), 22, FONT_SEMIBOLD, th->text);
        font_draw_center(f, r, "Alerts that arrive while you are busy are kept here", CC_PX + CC_PW / 2,
                         kb_ty(CC_PY + 334, 18), 18, FONT_MEDIUM, th->muted);
        return;
    }
    ui_scroll_follow(&g_first, ctx->notif_sel, ROWS_VISIBLE, g_count);
    int first = g_first;
    for (int i = first; i < g_count && i < first + ROWS_VISIBLE; ++i) {
        const note_t *n = note_at(i);
        int y = CC_PY + 72 + (i - first) * (ROW_H + 4);
        if (i == ctx->notif_sel) kb_focus_row(r, th, x, y, w, ROW_H);
        kb_marker(r, x + 18, y + ROW_H / 2 - 7, 14, n->err ? th->danger : (n->quiet ? th->control : th->accent));
        char t[24];
        when(n, t, sizeof(t));
        int tw = font_draw_right(f, r, t, x + w - 18, kb_ty(y + ROW_H / 2, 18), 18, FONT_MEDIUM, kb_row_muted(th, i == ctx->notif_sel));
        font_draw_ellipsis(f, r, n->msg, x + 46, kb_ty(y + ROW_H / 2, 20), w - 46 - tw - 40, 20, FONT_MEDIUM,
                           n->err && !kb_row_focused(i == ctx->notif_sel) ? th->danger_ink : kb_row_fg(th, i == ctx->notif_sel));
    }
    char foot[48];
    snprintf(foot, sizeof(foot), "%d of %d", ctx->notif_sel + 1, g_count);
    font_draw_tnum_right(f, r, foot, x + w, kb_ty(CC_PY + CC_PH - 28, 18), 18, FONT_MEDIUM, th->muted);
}
