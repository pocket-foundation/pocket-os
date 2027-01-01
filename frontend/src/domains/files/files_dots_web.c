/* SPDX-License-Identifier: AGPL-3.0-only */
/* The web companion in the new look: address, pin and code large, its switch and the browsers as rows (files_dots.h). */
#include "domains/files/files_dots.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/ui.h"
#include "core/webd_client.h"

#include <stdio.h>
#include <string.h>

/* The code as whole squares on cream: a phone does not read dots. */
static SDL_Texture *g_code;
static unsigned g_gen = ~0u;
#define CODE 340

static void code(const dk_t *k, const webd_status_t *s, int x, int y) {
    const SDL_Color cream = {0xF0, 0xE8, 0xD9, 255}, ink = {0x14, 0x15, 0x17, 255};
    static SDL_Renderer *owner;
    draw_rrect(k->r, x, y, CODE, CODE, DK_R, cream);
    if (s->qr_size <= 0) return;
    if (g_gen != s->qr_gen || owner != k->r || !g_code) {
        SDL_Texture *was = SDL_GetRenderTarget(k->r);
        int m = (CODE - 36) / s->qr_size, off = (CODE - m * s->qr_size) / 2;
        if (g_code && owner == k->r) SDL_DestroyTexture(g_code);
        g_code = SDL_CreateTexture(k->r, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, CODE, CODE);
        if (!g_code) return;
        owner = k->r;
        g_gen = s->qr_gen;
        SDL_SetTextureBlendMode(g_code, SDL_BLENDMODE_BLEND);
        SDL_SetRenderTarget(k->r, g_code);
        SDL_SetRenderDrawColor(k->r, cream.r, cream.g, cream.b, 0);
        SDL_RenderClear(k->r);
        SDL_SetRenderDrawColor(k->r, ink.r, ink.g, ink.b, 255);
        for (int j = 0; j < s->qr_size; ++j) for (int i = 0; i < s->qr_size; ++i)
            if (s->qr[j][i] == '1') SDL_RenderFillRect(k->r, &(SDL_Rect){off + i * m, off + j * m, m, m});
        SDL_SetRenderTarget(k->r, was);
    }
    SDL_RenderCopy(k->r, g_code, NULL, &(SDL_Rect){x, y, CODE, CODE});
}

static void uploads(const dk_t *k, const webd_status_t *s, int y) {
    const theme_t *th = k->th;
    int px = ui_px(19), step = px * 3 / 2 + 34;
    char t[40];
    if (s->nuploads == 0) {
        font_draw_center(k->f, k->r, "Nothing is being sent", 832, kb_ty(y + 20, px), px, FONT_MEDIUM, th->muted);
        dk_track(k, 673, y + 48, 23, 1, 13.8f, 0, 0);
        return;
    }
    for (int i = 0; i < s->nuploads && y + step <= 694; ++i, y += step) {
        const webd_upload_t *u = &s->uploads[i];
        double part = u->total > 0 ? (double)u->bytes / (double)u->total : 0;
        if (part > 1) part = 1;
        snprintf(t, sizeof(t), "%d%%", (int)(part * 100));
        int w = font_draw_right(k->f, k->r, t, 990, kb_ty(y + 14, px), px, FONT_MONO, th->muted);
        font_draw_ellipsis(k->f, k->r, u->name, 674, kb_ty(y + 14, px), 316 - w - 14, px, FONT_SEMIBOLD, th->text);
        dk_track(k, 673, y + 14 + px, 23, 1, 13.8f, part, part < 1);
    }
}

/* Its rows, from y down: the switch, a new pin (or "Try again"), sign out, each browser. */
static void rows(const dk_t *k, const webd_status_t *s, int y, int w, int bottom, int on, int problem) {
    static int first;
    int h = FD_ROW, vis = ui_rows_fit(bottom - y, h, 2), n = 1 + (on || problem) + (on && s->nsessions > 0 ? 1 + s->nsessions : 0), at = fs_net_sel();
    char v[32];
    if (at > n - 1) at = 0;
    ui_scroll_follow(&first, at, vis, n);
    snprintf(v, sizeof(v), "%d browser%s", s->nsessions, s->nsessions == 1 ? "" : "s");
    for (int i = first; i < n && i < first + vis; ++i, y += h + 2) {
        SDL_Rect q = {FD_X, y, w, h};
        int foc = i == at, last = i == n - 1 || i == first + vis - 1;
        dk_row_t row = {.label = "Companion", .pic = "wifi"};
        if (i == 1) { row.label = on ? "New pin" : "Try again"; row.pic = "repeat"; }
        else if (i == 2) { row.label = "Sign out all"; row.pic = "door"; row.value = v; }
        else if (i > 2) {
            const webd_session_t *b = &s->sessions[i - 3];
            row.label = b->label[0] ? b->label : "Browser";
            row.pic = "tv";
            row.value = foc && kb_row_focused(foc) ? "Sign out" : b->ip;
        }
        dk_row(k, q, &row, foc, last);
        if (i == 0) fs_dots_switch(k, q.x + q.w - 18, y + h / 2, s->enabled, foc);
    }
}

static void is_on(const dk_t *k, const webd_status_t *s) {
    const theme_t *th = k->th;
    const char *url = !strncmp(s->url, "http://", 7) ? s->url + 7 : s->url;
    int lp = ui_px(19), h = FD_ROW, list = 698 - 4 * (h + 2) + 2, y, px = 46;
    if (list < 420) list = 698 - 3 * (h + 2) + 2;   /* large text: the browsers scroll */
    dk_tile(k, (SDL_Rect){6, 6, 622, list - 18});
    dots_text(k->r, "Companion", 34, 32, 6, th->text, DOTS_LEFT);
    y = 110 + dk_text(k, "Send music, films, books and games from a phone or computer on the same Wi-Fi.", 36, 110, 566, 20, 2, FONT_MEDIUM, th->muted);
    float p = 8;
    int need = 2 * lp * 3 / 2 + 58 + (int)(9 * p), gap = (list - 30 - y - need) / 3;
    if (gap < 6) gap = 6;
    if (gap > 26) gap = 26;
    y += gap;
    font_draw(k->f, k->r, "Open this in a browser", 36, y, lp, FONT_MEDIUM, th->muted);
    y += lp * 3 / 2;
    while (px > 24 && font_measure(k->f, url, px, FONT_MONO) > 566) px -= 2;
    font_draw(k->f, k->r, url, 35, kb_ty(y + 24, px), px, FONT_MONO, th->text);
    y += 54 + gap;
    font_draw(k->f, k->r, "Pin", 36, y, lp, FONT_MEDIUM, th->muted);
    char pin[16];
    if (strlen(s->pin) == 6) snprintf(pin, sizeof(pin), "%.3s %.3s", s->pin, s->pin + 3);
    else snprintf(pin, sizeof(pin), "%s", s->pin);
    dots_text(k->r, pin, 34, y + lp * 3 / 2, p, th->text, DOTS_LEFT);
    rows(k, s, list, FD_W, 698, 1, 0);
    dk_tile(k, (SDL_Rect){646, 6, 372, 692});
    code(k, s, 662, 22);
    font_draw_center(k->f, k->r, "Or scan it", 832, kb_ty(396, ui_px(25)), ui_px(25), FONT_SEMIBOLD, th->text);
    uploads(k, s, 446);
}

void fs_dots_web(const dk_t *k) {
    webd_status_t s;
    webd_interest();
    webd_get(&s);
    if (s.reachable && !strcmp(s.state, "on")) { is_on(k, &s); return; }
    int problem = s.reachable && s.enabled && strcmp(s.state, "off") != 0, n = !s.reachable ? 0 : 1 + problem, h = FD_ROW, y = 698 - n * (h + 2);
    const char *t, *b, *art = "wifi";
    if (!s.reachable) { t = "Companion is not running"; b = "Restart the handheld to bring it back."; art = "server"; }
    else if (!s.enabled) { t = "Companion is off"; b = "Turn it on to send music, films, books and games from a browser. Only in your own Wi-Fi, and only with the pin."; art = "server"; }
    else if (!strcmp(s.state, "no_network")) { t = "No Wi-Fi yet"; b = "Connect in Settings, Network, Wi-Fi. The companion starts automatically then."; }
    else if (!strcmp(s.state, "port_busy")) { t = "Its port is taken"; b = "Another program is using it. Close it, then try again."; }
    else { t = "That didn't work"; b = s.error[0] ? s.error : "Something went wrong. Try again."; }
    dk_empty(k, (SDL_Rect){6, 6, 1012, n ? y - 18 : 692}, art, t, b);
    if (n) rows(k, &s, y, 1000, 700, 0, problem);
}
