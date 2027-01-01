/* SPDX-License-Identifier: AGPL-3.0-only */
/* The controller under both players (docs/ux/01-media-apps.md §2.2.1): every key stands where it is on the
 * handheld, with what it does now: arrows left, A B X Y right, F1 and F2 in the middle, L and R in the outer
 * corners with the time between them, the right stick below. The same place for a song, a film and fullscreen.
 * It is the whole legend: no hint bar under it. Nothing takes focus; a key that does nothing now is quiet, a key
 * just pressed lights up. Drawn into a texture when something in it changes, else one plain copy: a film redraws
 * the screen 24 to 60 times a second. Look: docs/player-keys-mock.html. */
#include "domains/media/media_ui.h"
#include "domains/media/media_pad.h"
#include "domains/media/media_session.h"
#include "core/fun.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

#define Y_TIME (546 - MEDIA_PAD_Y)      /* the shoulders and the time; all y in here are inside the zone */
#define Y_MID  (652 - MEDIA_PAD_Y)      /* the middle of the arrows and of A B X Y */
#define Y_R3   (738 - MEDIA_PAD_Y)
#define X_L    174
#define LIT_MS 160u

static struct { int key; Uint32 at; } g_lit = {-1, 0};

void media_pad_press(input_action_t act) {
    static const struct { input_action_t a; int k; } map[] = {
        {ACT_CONFIRM, P_A}, {ACT_BACK, P_B}, {ACT_CTX, P_X}, {ACT_SEC, P_Y}, {ACT_UP, P_UP}, {ACT_DOWN, P_DOWN}, {ACT_LEFT, P_LEFT},
        {ACT_RIGHT, P_RIGHT}, {ACT_L1, P_L1}, {ACT_R1, P_R1}, {ACT_L2, P_L2}, {ACT_R2, P_R2}, {ACT_F1, P_F1}, {ACT_F2, P_F2}, {ACT_R3, P_R3}};
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); ++i)
        if (map[i].a == act) { g_lit.key = map[i].k; g_lit.at = SDL_GetTicks(); }
}

int media_pad_wait_ms(int ms) {
    if (g_lit.key < 0) return ms;
    Uint32 gone = SDL_GetTicks() - g_lit.at;
    int left = gone >= LIT_MS ? 1 : (int)(LIT_MS - gone) + 1;
    return left < ms ? left : ms;
}

int media_pad_lit(void) {
    if (g_lit.key >= 0 && SDL_GetTicks() - g_lit.at >= LIT_MS) g_lit.key = -1;
    return g_lit.key;
}

static void set(pad_t *p, int k, const char *label, const char *val, int quiet) {
    snprintf(p->k[k].label, sizeof(p->k[k].label), "%s", label);
    p->k[k].has_val = val != NULL;
    snprintf(p->k[k].val, sizeof(p->k[k].val), "%s", val && !quiet ? val : "");
    p->k[k].quiet = quiet;
}

static void short_time(int sec, char *b, size_t n) {
    if (sec > 0) media_fmt_short(sec, b, n); else snprintf(b, n, "0:00");
}

/* What each key does now. idle: nothing is loaded at all. */
void media_pad_fill(pad_t *p, int is_music, int idle, int fs, const char *back) {
    const media_player_prefs_t *pr = media_prefs_get();
    const music_status_t *ms = media_session_status();
    const int stopped = !is_music && (idle || media_video_stopped()), still = idle || stopped;
    const int playing = idle ? 0 : is_music ? ms->playing : !stopped && pr->video_playing;
    int cnt = 0;
    if (is_music) { media_session_queue(&cnt); if (ms->count > 0) cnt = ms->count; } else cnt = media_vq_count();
    char big[12], v[48];
    snprintf(big, sizeof(big), "%d s", is_music ? 30 : 60);
    set(p, P_A, idle ? "Library" : playing ? "Pause" : "Play", NULL, 0);
    set(p, P_B, back, NULL, 0);
    set(p, P_X, fs ? "Exit" : "Fullscreen", NULL, idle);
    set(p, P_Y, "Options", NULL, idle);
    set(p, P_LEFT, "\xE2\x88\x92" "10 s", NULL, still);
    set(p, P_RIGHT, "+10 s", NULL, still);
    snprintf(v, sizeof(v), "\xE2\x88\x92%s", big); set(p, P_L2, v, NULL, still);
    snprintf(v, sizeof(v), "+%s", big);            set(p, P_R2, v, NULL, still);
    set(p, P_L1, "Previous", NULL, idle || (!is_music && cnt < 2));
    set(p, P_R1, "Next", NULL, idle || (cnt < 2 && (!is_music || pr->repeat == REPEAT_OFF)));
    int away = is_music && media_remote_on();
    set(p, P_R3, away ? "Play here" : "Stop", NULL, still && !away);
    media_deck_item_t it[4];
    media_deck_items(is_music, it);
    if (is_music && fs) { kb_sentence(v, sizeof(v), media_viz_style_name(media_viz_style_get())); set(p, P_UP, "Style", v, 0); }
    else set(p, P_UP, it[0].label, it[0].value, idle || it[0].dim);
    set(p, P_DOWN, it[1].label, it[1].value, idle);
    set(p, P_F1, it[2].label, it[2].value, idle);
    set(p, P_F2, it[3].label, it[3].value, idle);

    p->frac = -1;
    if (idle) return;
    int pos = is_music ? ms->pos_sec : stopped ? media_video_start_at() : pr->video_pos_sec, dur = is_music ? ms->dur_sec : media_video_dur(-1);
    if (pos < 0) pos = 0;
    if (dur > 0 && pos > dur) pos = dur;
    short_time(pos, p->pos, sizeof(p->pos));
    media_fmt_short(dur, p->dur, sizeof(p->dur));
    p->frac = dur > 0 ? (int)((long long)pos * 1000 / dur) : 0;
    if (!fs) return;
    const char *t = is_music ? ms->title : media_video_title(-1);
    if (!t || !t[0]) t = is_music ? "Untitled" : "Video";
    if (is_music && ms->artist[0]) snprintf(p->title, sizeof(p->title), "%s \xC2\xB7 %s", t, ms->artist);
    else snprintf(p->title, sizeof(p->title), "%s", t);
}

/* ---- drawing, y counted from the top of the zone ---- */

static const SDL_Color INK = {243, 244, 248, 255}, MUT = {156, 161, 180, 255}, SOFT = {196, 200, 214, 255}, QUIET = {109, 115, 137, 255},
                       GREY = {48, 52, 74, 255}, DIM = {31, 34, 48, 255}, LIT = {236, 238, 244, 255}, DARK = {26, 30, 42, 255};
typedef struct { SDL_Renderer *r; font_ctx_t *f; const theme_t *th; const pad_t *p; } pd_t;
typedef enum { AL_L, AL_C, AL_R } al_t;

/* One text, centred on y; cut to max with an ellipsis (0: whole). */
static int text(const pd_t *d, int x, int y, const char *s, int px, int style, SDL_Color c, al_t al, int max) {
    int w = font_measure_tnum(d->f, s, px, style);
    if (max > 0 && w > max) {
        font_draw_ellipsis(d->f, d->r, s, al == AL_L ? x : al == AL_R ? x - max : x - max / 2, kb_ty(y, px), max, px, style, c);
        return max;
    }
    font_draw_tnum(d->f, d->r, s, al == AL_L ? x : al == AL_R ? x - w : x - w / 2, kb_ty(y, px), px, style, c);
    return w;
}

/* The label of a key, or the label with its value under it. */
static int label(const pd_t *d, int k, int x, int y, al_t al, int max) {
    const pad_key_t *q = &d->p->k[k];
    int px = d->p->px, half = px * 62 / 100;
    if (!q->val[0]) return text(d, x, y, q->label, px, FONT_MEDIUM, q->quiet ? QUIET : INK, al, max);
    text(d, x, y - half, q->label, px, FONT_MEDIUM, MUT, al, max);
    return text(d, x, y + half, q->val, px, FONT_SEMIBOLD, INK, al, max);
}

/* A key cap. corner: 1 round at the outer left, 2 at the outer right (the shoulders). */
static void cap(const pd_t *d, int k, const char *name, int x, int y, int w, int h, int rad, int corner) {
    int lit = d->p->lit == k, quiet = d->p->k[k].quiet;
    SDL_Color bg = lit ? LIT : quiet ? DIM : GREY, fg = lit ? DARK : quiet ? QUIET : INK;
    if (!lit && !quiet && (k == P_A || k == P_B)) fg = kb_key_r(d->r, d->th, x, y, w, h, rad, k == P_A ? KEY_PRI : KEY_ESC, 0);
    else {
        draw_rrect(d->r, x, y, w, h, corner ? 20 : rad, bg);
        if (corner) {   /* only the outer top corner is round like the handheld's */
            draw_rrect(d->r, x, y + h / 2 - 10, w, h / 2 + 10, 10, bg);
            draw_rrect(d->r, corner == 1 ? x + w / 2 - 10 : x, y, w / 2 + 10, h, 10, bg);
        }
    }
    text(d, x + w / 2, y + h / 2, name, h < 40 && k == P_R3 ? 16 : 18, FONT_BOLD, fg, AL_C, 0);
}

static void cross(const pd_t *d) {
    static const struct { int k, dx, dy; } arm[4] = {{P_UP, 0, -42}, {P_DOWN, 0, 42}, {P_LEFT, -42, 0}, {P_RIGHT, 42, 0}};
    const pad_key_t *q = d->p->k;
    SDL_Color bg = q[P_UP].quiet && q[P_DOWN].quiet && q[P_LEFT].quiet && q[P_RIGHT].quiet ? DIM : GREY;
    draw_rrect(d->r, X_L - 21, Y_MID - 63, 42, 126, 13, bg);
    draw_rrect(d->r, X_L - 63, Y_MID - 21, 126, 42, 13, bg);
    for (int i = 0; i < 4; ++i) {
        int lit = d->p->lit == arm[i].k, x = X_L + arm[i].dx, y = Y_MID + arm[i].dy, sx = arm[i].dx / 42, sy = arm[i].dy / 42;
        if (lit) draw_rrect(d->r, x - 21, y - 21, 42, 42, 13, LIT);
        draw_tri(d->r, x + sx * 6.0f, y + sy * 6.0f, x - sx * 5.0f - sy * 7.0f, y - sy * 5.0f - sx * 7.0f, x - sx * 5.0f + sy * 7.0f,
                 y - sy * 5.0f + sx * 7.0f, lit ? DARK : d->p->k[arm[i].k].quiet ? QUIET : INK);
    }
}

/* The shoulders in the outer corners, the time between the keys that move it. */
static void shoulders(const pd_t *d) {
    const pad_t *p = d->p;
    const int px = p->px, wide = font_measure_tnum(d->f, p->k[P_L1].label, px, FONT_MEDIUM) + 22, W = SCREEN_W;
    static const char *const name[4] = {"L1", "L2", "R1", "R2"};
    static const int key[4] = {P_L1, P_L2, P_R1, P_R2};
    int lw = 0;
    for (int i = 0; i < 4; ++i) {
        int right = i >= 2, in = 32 + (i & 1) * (68 + wide), x = right ? W - in - 58 : in, tx = right ? x - 10 : x + 68;
        cap(d, key[i], name[i], x, Y_TIME - 20, 58, 40, 10, i & 1 ? 0 : right ? 2 : 1);
        int w = label(d, key[i], tx, Y_TIME, right ? AL_R : AL_L, 0);
        if ((i & 1) && w > lw) lw = w;
    }
    if (p->frac < 0) return;
    int a = 32 + 68 + wide + 68 + lw + 30, b = W - a;
    text(d, a, Y_TIME - 10, p->pos, p->tpx, FONT_SEMIBOLD, INK, AL_L, 0);
    text(d, b, Y_TIME - 10, p->dur, p->tpx, FONT_MEDIUM, SOFT, AL_R, 0);
    kb_bar(d->r, a, Y_TIME + 11, b - a, 8, p->frac / 1000.0, (SDL_Color){255, 255, 255, 46}, INK);
}

static void zone(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const pad_t *p) {
    const pd_t d = {r, f, th, p};
    draw_rect(r, 0, 0, SCREEN_W, MEDIA_PAD_H, (SDL_Color){16, 18, 26, 255});
    shoulders(&d);
    cross(&d);
    const int px = p->px, up = 45 + (px - 18) * 100 / 18 * 30 / 100;   /* two lines beside the arrows: further out when the text is big */
    label(&d, P_LEFT, X_L - 73, Y_MID, AL_R, 0);
    label(&d, P_RIGHT, X_L + 73, Y_MID, AL_L, 0);
    label(&d, P_UP, X_L + 33, Y_MID - up, AL_L, 210);
    label(&d, P_DOWN, X_L + 33, Y_MID + up, AL_L, 210);
    for (int i = 0; i < 2; ++i) {
        int cx = i ? 569 : 455, k = i ? P_F2 : P_F1;
        cap(&d, k, i ? "F2" : "F1", cx - 34, Y_MID - 57, 68, 32, 16, 0);
        label(&d, k, cx, Y_MID - 4 + px * 62 / 100, AL_C, 112);
    }
    int cx = SCREEN_W - 32 - 31 - font_measure_tnum(f, "Fullscreen", px, FONT_MEDIUM);
    if (cx > 850) cx = 850;
    /* A confirms and B goes back; with the two swapped the jobs change places, not the letters */
    int east = p->swap ? P_B : P_A, south = p->swap ? P_A : P_B;
    cap(&d, P_X, "X", cx - 21, Y_MID - 63, 42, 42, 15, 0);
    cap(&d, P_Y, "Y", cx - 63, Y_MID - 21, 42, 42, 15, 0);
    cap(&d, east, "A", cx + 21, Y_MID - 21, 42, 42, 15, 0);
    cap(&d, south, "B", cx - 21, Y_MID + 21, 42, 42, 15, 0);
    label(&d, P_X, cx + 31, Y_MID - 44, AL_L, 0);
    label(&d, P_Y, cx - 73, Y_MID, AL_R, 0);
    label(&d, east, cx + 73, Y_MID, AL_L, 0);
    label(&d, south, cx + 31, Y_MID + 44, AL_L, 0);
    cap(&d, P_R3, "R3", cx - 20, Y_R3 - 19, 40, 38, 19, 0);
    label(&d, P_R3, cx + 31, Y_R3, AL_L, 0);
    if (p->title[0]) text(&d, 32, px > 18 ? 749 - MEDIA_PAD_Y : Y_R3, p->title, px < 20 ? 20 : 22, FONT_SEMIBOLD, INK, AL_L, cx - 20 - 32 - 24);
}

void media_pad_render(app_ctx_t *ctx, SDL_Renderer *r, int is_music, int idle, const char *back) {
    static struct { SDL_Texture *t; SDL_Renderer *r; pad_t p; } c;
    const ui_metrics_t *m = ui_m();
    pad_t p;
    memset(&p, 0, sizeof(p));   /* padding and the rest of the strings too: compared with memcmp */
    p.lit = media_pad_lit(); p.swap = ui_swap_ab(); p.px = m->meta_px; p.tpx = m->secondary_px < 26 ? m->secondary_px : 26;
    media_pad_fill(&p, is_music, idle, shell_is_fullscreen(ctx), back);
    if (!c.t || c.r != r || memcmp(&c.p, &p, sizeof(p)) != 0) {
        if (c.t) SDL_DestroyTexture(c.t);
        SDL_BlendMode bm;
        SDL_GetRenderDrawBlendMode(r, &bm);
        fun_target_t sv;
        c.t = fun_target_begin(r, SCREEN_W, MEDIA_PAD_H, app_theme(ctx)->bg, &sv);
        if (c.t) {
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            zone(r, app_font(ctx), app_theme(ctx), &p);
            fun_target_end(r, &sv);
            SDL_SetTextureBlendMode(c.t, SDL_BLENDMODE_NONE);
        }
        SDL_SetRenderDrawBlendMode(r, bm);
        c.r = r; c.p = p;
    }
    SDL_Rect dst = {0, MEDIA_PAD_Y, SCREEN_W, MEDIA_PAD_H};
    if (c.t) { SDL_RenderCopy(r, c.t, NULL, &dst); return; }
    SDL_Rect was;   /* no render targets: draw it in place */
    SDL_RenderGetViewport(r, &was);
    SDL_RenderSetViewport(r, &dst);
    zone(r, app_font(ctx), app_theme(ctx), &p);
    SDL_RenderSetViewport(r, &was);
}
