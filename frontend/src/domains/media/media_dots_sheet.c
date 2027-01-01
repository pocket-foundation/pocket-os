/* SPDX-License-Identifier: AGPL-3.0-only */
/* The pages behind Options in the new Console UI: info, sleep timer, equaliser, display and visualiser, subtitles and
 * audio track. Rows at the left, a tile at the right that shows what the chosen row means. */
#include "domains/media/media_dots.h"
#include "domains/media/media_vsheet.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

static const SDL_Rect TILE = {654, 83, 364, 615};
#define TX 668
#define TW 336

static SDL_Rect list_area(void) { return (SDL_Rect){12, 82, 612, DK_BOT - 82}; }

/* ---- info ---- */

int md_info_rows(void) { return (DK_BOT - 84) / ui_px(56); }

void md_info(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r) {
    dk_t k = md_kit(ctx, r);
    const media_info_row_t *rows;
    int n = media_info_rows(&rows), vis = md_info_rows(), top = st->info_top, rh = ui_px(56), px = ui_px(21), vx = 24 + ui_px(212);
    int vid = media_session_tab() == MEDIA_TAB_VIDEO;
    md_page(&k, "Info");
    if (vx > 310) vx = 310;
    if (top > n - vis) top = n - vis;
    if (top < 0) top = 0;
    for (int i = 0; i < vis && top + i < n; ++i) {
        const media_info_row_t *w = &rows[top + i];
        int cy = 84 + i * rh + rh / 2;
        font_draw_ellipsis(k.f, r, w->label, 30, kb_ty(cy, px), vx - 42, px, FONT_MEDIUM, k.th->muted);
        if (!w->mid) { font_draw_ellipsis(k.f, r, w->val, vx, kb_ty(cy, px), 640 - vx, px, FONT_SEMIBOLD, k.th->text); continue; }
        static char fit[320], src[320];
        static int fpx;
        if (fpx != px || strcmp(src, w->val) != 0) {   /* fitted once: it measures many times */
            media_info_fit(k.f, w->val, 640 - vx, px, fit, sizeof(fit));
            snprintf(src, sizeof(src), "%s", w->val);
            fpx = px;
        }
        font_draw(k.f, r, fit, vx, kb_ty(cy, px), px, FONT_SEMIBOLD, k.th->text);
    }
    dk_tile(&k, TILE);
    const SDL_Rect p = {671, 100, 330, vid ? 186 : 330};
    if (vid) md_video(&k, media_video_cur_path(), p, DK_PIC_R, k.th->surface); else md_cover(&k, -1, p, DK_PIC_R, k.th->surface);
    const char *t = vid ? media_video_title(-1) : media_session_status()->title;
    md_title_fit(&k, t && t[0] ? t : "Untitled", 672, p.y + p.h + 22, 328, 676 - p.y - p.h - 22, 40, k.th->text);
}

/* ---- sleep timer ---- */

static void tick_row(const dk_t *k, SDL_Rect q, const char *label, const char *sub, const char *val, int on, int foc, int last) {
    dk_row_t w = {.label = label, .sub = sub, .value = val, .pic = on ? "tick" : ""};
    dk_row(k, q, &w, foc, last);
}

static const int MIN[SLEEP_COUNT] = {0, 15, 30, 60};

static void sleep_row(const dk_t *k, int i, SDL_Rect q, int foc, int last, void *u) {
    char l[24] = "Off", v[24] = "";
    int on = (int)media_prefs_get()->sleep_timer == i, rem = media_sleep_remaining_sec();
    (void)u;
    if (i) snprintf(l, sizeof(l), "%d minutes", MIN[i]);
    if (i && on && rem > 0) snprintf(v, sizeof(v), "%d:%02d left", rem / 60, rem % 60);
    tick_row(k, q, l, NULL, v, on, foc, last);
}

void md_sleep(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r) {
    dk_t k = md_kit(ctx, r);
    int i = st->sleep_sel, rem = media_sleep_remaining_sec(), run = i && rem > 0 && (int)media_prefs_get()->sleep_timer == i;
    int m = run ? (rem + 59) / 60 : MIN[i];
    char n[12], s[120];
    md_page(&k, "Sleep timer");
    md_list(&k, list_area(), ui_px(60), SLEEP_COUNT, i, 0x720u, sleep_row, NULL);
    dk_tile(&k, TILE);
    if (i) snprintf(n, sizeof(n), "%d", m); else snprintf(n, sizeof(n), "Off");
    dots_text(r, n, TX, 124, i ? 16.0f : 13.0f, k.th->text, DOTS_LEFT);
    if (i) font_draw(k.f, r, run ? (m == 1 ? "minute left" : "minutes left") : "minutes", TX, kb_ty(296, ui_px(26)), ui_px(26), FONT_MEDIUM, k.th->text);
    dots_field(r, TX, 344, 12, 5, m, 27.6f, 0.76f, k.th->text, k.th->track);
    if (!i) snprintf(s, sizeof(s), "It plays on until you stop it.");
    else if (run) snprintf(s, sizeof(s), "Then it pauses automatically. The place is kept.");
    else snprintf(s, sizeof(s), "It pauses automatically after %d minutes. The place is kept.", MIN[i]);
    dk_text(&k, s, TX, 514, TW, 21, 5, FONT_MEDIUM, k.th->muted);
}

/* ---- equaliser ---- */

static const char *const BAND[MEDIA_EQ_BANDS] = {"Low end", "Voices", "Detail"};

static void eq_row(const dk_t *k, int i, SDL_Rect q, int foc, int last, void *u) {
    static const char *const HZ[MEDIA_EQ_BANDS] = {"120 Hz", "1 kHz", "8 kHz"};
    const media_sheet_state_t *st = u;
    char l[48], v[16] = "";
    if (i < MEDIA_EQ_BANDS) snprintf(l, sizeof(l), "%s \xC2\xB7 %s", BAND[i], HZ[i]); else snprintf(l, sizeof(l), "Reset to flat");
    dk_row_t w = {.label = l, .pic = "", .off = i == MEDIA_EQ_BANDS && media_eq_is_flat()};
    dk_row(k, q, &w, foc, last);
    if (i == MEDIA_EQ_BANDS) return;
    int db = media_eq_band(i);
    if (db) snprintf(v, sizeof(v), "%+d", db); else snprintf(v, sizeof(v), "0");
    md_value(k, q, v, foc, foc && st->eq_adjust, db > -MEDIA_EQ_MAX_DB, db < MEDIA_EQ_MAX_DB);
}

void md_eq(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r) {
    dk_t k = md_kit(ctx, r);
    const float p = 15, d = 17;
    const int cy = 296, px = ui_px(19);
    md_page(&k, "Equaliser");
    md_list(&k, list_area(), ui_px(60), MEDIA_EQ_BANDS + 1, st->eq_row, 0x730u, eq_row, (void *)st);
    dk_tile(&k, TILE);
    for (int b = 0; b < MEDIA_EQ_BANDS; ++b) {
        int db = media_eq_band(b), cx = 716 + b * 120, sel = st->eq_row == b, x = cx - (int)(1.5f * d);
        SDL_Color on = sel ? k.th->text : k.th->muted;
        for (int i = -MEDIA_EQ_MAX_DB; i <= MEDIA_EQ_MAX_DB; ++i) {   /* from the middle up or down to the value */
            int lit = i == 0 || (db > 0 && i > 0 && i <= db) || (db < 0 && i < 0 && i >= db);
            dots_field(r, x, cy - (int)((float)i * p), 3, 1, lit ? 3 : 0, d, lit ? 0.8f : 0.5f, on, k.th->track);
        }
        font_draw_center(k.f, r, BAND[b], cx, kb_ty(516, px), px, FONT_SEMIBOLD, on);
    }
    char s[80];
    if (media_eq_is_flat()) snprintf(s, sizeof(s), "The middle row is untouched");
    else snprintf(s, sizeof(s), "Each row is 1 dB");
    font_draw_center(k.f, r, s, TILE.x + TILE.w / 2, kb_ty(566, px), px, FONT_MEDIUM, k.th->muted);
}

/* ---- display and visualiser ---- */

const char *md_display_name(int m) {
    static const char *const N[DISP_COUNT] = {"Cover", "Cover and visualiser", "Visualiser", "Clock only"};
    return m >= 0 && m < DISP_COUNT ? N[m] : N[0];
}

void md_display_nav(media_sheet_state_t *st, input_action_t act) {
    int at = st->disp_zone ? DISP_COUNT + st->viz_sel : st->disp_sel, n = DISP_COUNT + VIZ_COUNT;
    if (act == ACT_UP && at > 0) --at;
    if (act == ACT_DOWN && at < n - 1) ++at;
    st->disp_zone = at >= DISP_COUNT;
    if (st->disp_zone) st->viz_sel = at - DISP_COUNT; else st->disp_sel = at;
}

static void disp_row(const dk_t *k, int i, SDL_Rect q, int foc, int last, void *u) {
    int v = i - DISP_COUNT;
    (void)u;
    if (v < 0) tick_row(k, q, md_display_name(i), NULL, NULL, (int)media_display_mode_get() == i, foc, last);
    else tick_row(k, q, media_viz_style_name((media_viz_style_t)v), NULL, "Visualiser", (int)media_viz_style_get() == v, foc, last);
}

void md_display(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r) {
    static const char *const SAY[DISP_COUNT] = {"The cover large, the time under it.", "The cover small, the picture above it.", "The picture alone, edge to edge.", "Nothing but the time, for the night."};
    dk_t k = md_kit(ctx, r);
    int z = st->disp_zone, viz = z ? st->viz_sel : (int)media_viz_style_get();
    const SDL_Rect p = {668, 104, 336, 184};
    md_page(&k, "Display and visualiser");
    md_list(&k, list_area(), ui_px(60), DISP_COUNT + VIZ_COUNT, z ? DISP_COUNT + st->viz_sel : st->disp_sel, 0x740u, disp_row, NULL);
    dk_tile(&k, TILE);
    if (!z && st->disp_sel == DISP_ART) md_cover(&k, -1, (SDL_Rect){744, p.y, 184, 184}, DK_PIC_R, k.th->surface);
    else if (!z && st->disp_sel == DISP_NONE) {
        char t[16];
        md_pos(media_session_status()->pos_sec, t, sizeof(t));
        dots_text(r, t, p.x + p.w / 2, p.y + 52, 9, k.th->text, DOTS_CENTER);
    } else media_viz_render(r, p.x, p.y, p.w, p.h, viz, media_session_status()->playing, k.th);
    int h = dk_title(&k, z ? media_viz_style_name((media_viz_style_t)viz) : md_display_name(st->disp_sel), TX, 326, TW, 44, 28, 2, k.th->text);
    dk_text(&k, z ? "Moves with the music, full screen." : SAY[st->disp_sel], TX, 326 + h + 14, TW, 21, 4, FONT_MEDIUM, k.th->muted);
}

/* ---- subtitles, audio track ---- */

static void sub_row(const dk_t *k, int i, SDL_Rect q, int foc, int last, void *u) {
    const media_vsheet_t *v = u;
    int row = i - 1 - v->n, any = 0;
    for (int t = 0; t < v->n; ++t) any |= v->t[t].selected;
    if (i == 0) { tick_row(k, q, "Off", v->n ? NULL : "No subtitles found for this video", NULL, !any, foc, last); return; }
    if (row < 0) {
        const video_track_t *t = &v->t[i - 1];
        char l[72];
        kb_sentence(l, sizeof(l), t->label);
        tick_row(k, q, l, t->detail, NULL, t->selected, foc, last);
        return;
    }
    static const char *const N[VS_VALUE_ROWS] = {"Size", "Delay", "Position"};
    int d = video_player_sub_delay_ms(), a = d < 0 ? -d : d, sz = video_player_sub_size(), ps = video_player_sub_pos();
    char val[32];
    tick_row(k, q, N[row], NULL, NULL, 0, foc, last);
    if (row == VS_ROW_DELAY) {
        snprintf(val, sizeof(val), "%s%d.%d s", d > 0 ? "+" : d < 0 ? "\xE2\x88\x92" : "", a / 1000, a % 1000 / 100);
        md_value(k, q, val, foc, foc, d > -VIDEO_SUB_DELAY_MAX, d < VIDEO_SUB_DELAY_MAX);
    } else if (row == VS_ROW_SIZE) md_value(k, q, video_sub_size_name(sz), foc, foc, sz > 0, sz < VIDEO_SUB_SIZES - 1);
    else md_value(k, q, video_sub_pos_name(ps), foc, foc, ps > 0, ps < VIDEO_SUB_POSITIONS - 1);
}

static void subs(const dk_t *k, const media_vsheet_t *v) {
    static const int PX[VIDEO_SUB_SIZES] = {16, 20, 26}, UP[VIDEO_SUB_POSITIONS] = {30, 52, 80};
    const char *on = NULL;
    char name[72] = "Off";
    for (int i = 0; i < v->n; ++i) if (v->t[i].selected) on = v->t[i].label;
    if (on) kb_sentence(name, sizeof(name), on);
    md_page(k, "Subtitles");
    md_list(k, list_area(), ui_px(60), 1 + v->n + VS_VALUE_ROWS, v->sel, 0x750u + (unsigned)v->n * 16, sub_row, (void *)v);
    dk_tile(k, TILE);
    const SDL_Rect p = {660, 96, 352, 300};
    md_video(k, media_video_cur_path(), p, DK_PIC_R, k->th->surface);
    if (on) {   /* over a film: white with a dark edge, as mpv draws them */
        int px = PX[video_player_sub_size()], y = kb_ty(p.y + p.h - UP[video_player_sub_pos()], px);
        static const int D[4][2] = {{-1, 1}, {1, 1}, {0, 2}, {0, -1}};
        for (int i = 0; i < 5; ++i)
            font_draw_center(k->f, k->r, "They look like this", p.x + p.w / 2 + (i < 4 ? D[i][0] : 0), y + (i < 4 ? D[i][1] : 0), px, FONT_SEMIBOLD, i < 4 ? (SDL_Color){0, 0, 0, 255} : (SDL_Color){250, 250, 250, 255});
    }
    int h = dk_say(k, name, 664, 436, 340, 5, 3.4f, 2, k->th->text);
    dk_text(k, on ? "This is how large they are on the film, and where." : v->n ? "Choose a language to show them." : "Put a file with the same name and .srt beside the video.", TX, 436 + h + 26, TW, 21, 4, FONT_MEDIUM, k->th->muted);
}

static void aud_row(const dk_t *k, int i, SDL_Rect q, int foc, int last, void *u) {
    const media_vsheet_t *v = u;
    char l[72];
    kb_sentence(l, sizeof(l), v->t[i].label);
    tick_row(k, q, l, v->t[i].detail, NULL, v->t[i].selected, foc, last);
}

void md_vsheet(app_ctx_t *ctx, SDL_Renderer *r) {
    static const int SKY[21] = {3, 6, 9, 5, 11, 14, 8, 12, 16, 10, 6, 12, 15, 9, 4, 8, 11, 6, 3, 5, 2};
    dk_t k = md_kit(ctx, r);
    const media_vsheet_t *v = media_vsheet_state();
    if (v->kind == VSHEET_SUBS) { subs(&k, v); return; }
    md_page(&k, "Audio track");
    if (v->n <= 0) { dk_empty(&k, (SDL_Rect){6, 70, 1012, 628}, "ear", "No sound in it", "This video has no audio track."); return; }
    md_list(&k, list_area(), ui_px(70), v->n, v->sel, 0x790u, aud_row, (void *)v);
    dk_tile(&k, TILE);
    for (int i = 0; i < 21; ++i) dots_field(r, 666 + (int)((float)i * 15.6f), 190 + (int)((float)(16 - SKY[i]) * 15.6f), 1, SKY[i], SKY[i], 15.6f, 0.78f, k.th->text, k.th->text);
    const video_track_t *t = &v->t[v->sel < v->n ? v->sel : 0];
    char l[72];
    kb_sentence(l, sizeof(l), t->label);
    int h = dk_title(&k, l, TX, 474, TW, 46, 28, 2, k.th->text);
    dk_text(&k, t->detail, TX, 474 + h + 10, TW, 20, 3, FONT_MEDIUM, k.th->muted);
}
