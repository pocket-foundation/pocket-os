/* SPDX-License-Identifier: AGPL-3.0-only */
/* The media card: what plays and the three buttons that run it, drawn the same
 * way in the Control Center and in the in-game menu (media_session.h,
 * media_card_*). Cover, title, artist, a position bar, then one row of keys that
 * carry their physical button: L1 previous, X play / pause (the one yellow key),
 * R1 next. A quiet line under it names L2 / R2 (how loud) and Y (the list). It is
 * never a focus stop: the host hands its presses to media_card_action() and one
 * press acts at once. While a browser plays (media_remote.c) it says which one, L2 /
 * R2 are its volume and R3 brings the sound back. A tall box puts a large cover on top; a low one puts it
 * beside the title. The keys keep their distance to the box's bottom in both.
 * Motion only after a press: the pressed key flashes, a new title slides in.
 * media_transport() is the one place that knows what previous / play / next do;
 * the hotkey chords (shell_music.c) use it too. */
#include "domains/media/media_session.h"
#include "core/audio_out.h"
#include "core/fun.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/sprite.h"
#include "core/ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COVER_MAX 320
#define COVER_R   16

typedef struct {
    int has, playing, video, next;   /* next: there is something after this item */
    const char *title, *sub;
    char subbuf[200];
    double frac;                     /* < 0: no position bar */
} now_t;

static motion_t     g_pulse, g_slide;
static int          g_pulse_key = -1;
static unsigned     g_title_key, g_tex_key;
static SDL_Texture *g_tex, *g_src;   /* the cover at the size drawn, corners rounded: made once per song */
static int          g_tex_sz;

void media_card_shutdown(void) {
    if (g_tex) SDL_DestroyTexture(g_tex);
    g_tex = g_src = NULL;
}

static unsigned hash(unsigned h, const char *s) {
    while (*s) h = (h ^ (unsigned char)*s++) * 16777619u;
    return h * 16777619u;
}

/* A video behind a loaded game counts as nothing: the two never play together. */
static int loaded(void) {
    if (!media_session_connected() && !media_session_video_active()) return 0;   /* the old title outlives the daemon */
    const char *t = media_session_now_title();
    if (!t || !t[0]) return 0;
    return media_session_cur_video() ? !media_session_held() : media_session_has_track();
}

static int at_end(void) {   /* the daemon's own rule for NEXT */
    const music_status_t *s = media_session_status();
    const media_player_prefs_t *p = media_prefs_get();
    return p->repeat == REPEAT_OFF && !p->shuffle && !s->queue && s->index + 1 >= s->count;
}

static int vol_now(void) { return media_remote_on() ? media_session_status()->out_vol : media_mixer_get()->music_vol; }

static void read_now(now_t *c) {
    const music_status_t *s = media_session_status();
    memset(c, 0, sizeof(*c));
    c->frac = -1.0;
    c->has = loaded();
    c->sub = "";
    if (!c->has) { c->title = media_session_connected() ? "Nothing playing" : "Music isn't available"; return; }
    c->title = media_session_now_title();
    c->playing = media_session_now_playing();
    c->video = media_session_cur_video();
    c->next = !at_end();
    c->sub = c->video ? "Video" : s->artist[0] ? s->artist : "Unknown artist";
    if (c->video) return;
    if (media_remote_on()) c->sub = media_remote_words(c->subbuf, sizeof(c->subbuf));
    else if (audio_out_bt() && audio_out_name()[0]) {   /* where it plays, when that is not the handheld */
        snprintf(c->subbuf, sizeof(c->subbuf), "%.90s \xC2\xB7 %.80s", c->sub, audio_out_name());
        c->sub = c->subbuf;
    }
    if (s->dur_sec > 0) {
        int p = s->pos_sec < 0 ? 0 : s->pos_sec > s->dur_sec ? s->dur_sec : s->pos_sec;
        c->frac = (double)p / s->dur_sec;
    }
}

/* ---- actions ---- */

int media_transport(app_ctx_t *ctx, int what, int toast) {
    if (!loaded()) {
        if (!media_session_connected()) shell_toast(ctx, "The music service isn't answering", 1);
        else if (toast) shell_toast(ctx, "Nothing playing. Press menu, then X", 0);
        return 0;
    }
    int video = media_session_cur_video();
    if (what > 0 && at_end()) {
        shell_toast(ctx, video ? "This is the last video" : "This is the last song", 0);
        return 0;
    }
    if (!what) media_session_toggle_active();
    else if (video) media_video_step(what);   /* the next item may be a song */
    else media_session_cmd(what > 0 ? "NEXT" : "PREV");   /* the status is fresh after a command */
    if (toast) {
        char m[96];
        const char *t = media_session_now_title();
        snprintf(m, sizeof(m), "%s \xC2\xB7 %.70s", what > 0 ? "Next" : what < 0 ? "Previous"
                 : media_session_now_playing() ? "Playing" : "Paused", t && t[0] ? t : "Video");
        shell_toast(ctx, m, 0);
    }
    return 1;
}

int media_card_action(app_ctx_t *ctx, input_action_t act) {
    if (act == ACT_R3) return media_remote_home(ctx);
    int key = act == ACT_L1 ? 0 : act == ACT_CTX ? 1 : act == ACT_R1 ? 2 : act == ACT_L2 || act == ACT_R2 ? 3 : -1;
    if (key < 0) return 0;
    if (!loaded() && media_session_connected()) return key == 1 ? 2 : 1;   /* X: pick something to play */
    if (key == 3) {   /* how loud music is under the master volume */
        if (!loaded() || media_session_cur_video()) return 1;
        if (media_remote_on()) media_remote_volume(act == ACT_R2 ? +5 : -5);
        else media_mixer_adjust(1, act == ACT_R2 ? +5 : -5);
    } else if (!media_transport(ctx, key - 1, 0)) return 1;
    g_pulse_key = key;
    motion_set(&g_pulse, 1.0f);
    motion_to(&g_pulse, 0.0f, MO_POP + 120);
    return 1;
}

unsigned media_card_sig(void) {
    now_t c;
    read_now(&c);
    unsigned h = hash(hash(2166136261u, c.title), c.sub);
#define MIX(v) (h = (h ^ (unsigned)(v)) * 16777619u)
    MIX(c.playing); MIX(c.next); MIX(c.has); MIX(vol_now());
    MIX(c.frac * 400.0 + 1.0);   /* about one step per pixel of the bar */
    MIX(motion_get(&g_pulse) * 255.0f); MIX(motion_get(&g_slide) * 255.0f);
#undef MIX
    return h;
}

/* ---- drawing ---- */

/* The cover at sz px with round corners, cached per song; NULL = none, or still loading. */
static SDL_Texture *cover(SDL_Renderer *r, int sz) {
    SDL_Texture *src = media_art_now(r, sz > MEDIA_ART_MID ? MEDIA_ART_BIG : MEDIA_ART_MID);
    if (!src || sz > COVER_MAX) return NULL;
    if (g_tex && src == g_src && sz == g_tex_sz && g_tex_key == g_title_key) return g_tex;   /* a freed cover's address is reused */
    media_card_shutdown();
    Uint32 *px = malloc((size_t)sz * (size_t)sz * 4);
    if (!px) return NULL;
    fun_target_t sv;
    SDL_Texture *t = fun_target_begin(r, sz, sz, (SDL_Color){0, 0, 0, 255}, &sv);
    if (!t) { free(px); return NULL; }
    SDL_RenderCopy(r, src, NULL, NULL);
    SDL_Rect all = {0, 0, sz, sz};
    int ok = SDL_RenderReadPixels(r, &all, SDL_PIXELFORMAT_ARGB8888, px, sz * 4) == 0;
    fun_target_end(r, &sv);
    SDL_DestroyTexture(t);
    if (!ok) { free(px); return NULL; }
    for (int y = 0; y < sz; ++y) for (int x = 0; x < sz; ++x) {
        float dx = x < COVER_R ? COVER_R - x - 0.5f : x >= sz - COVER_R ? x + 0.5f - (sz - COVER_R) : 0;
        float dy = y < COVER_R ? COVER_R - y - 0.5f : y >= sz - COVER_R ? y + 0.5f - (sz - COVER_R) : 0;
        float a = COVER_R + 0.5f - SDL_sqrtf(dx * dx + dy * dy);
        a = a < 0 ? 0 : a > 1 ? 1 : a;
        px[y * sz + x] = (px[y * sz + x] & 0xFFFFFFu) | ((Uint32)(a * 255.0f) << 24);
    }
    g_tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, sz, sz);
    if (g_tex) SDL_UpdateTexture(g_tex, NULL, px, sz * 4);
    free(px);
    if (!g_tex) return NULL;
    SDL_SetTextureBlendMode(g_tex, SDL_BLENDMODE_BLEND);
    g_src = src; g_tex_sz = sz; g_tex_key = g_title_key;
    return g_tex;
}

/* One key: its button and its mark, centred as a pair; `right` puts the button on the outer side. */
static void key(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, SDL_Rect b, int id, kb_key_style_t st, const char *chip,
                int glyph, const char *label, int px, int on, int right) {
    SDL_Color ink = kb_key(r, th, b.x, b.y, b.w, b.h, st, 0);
    float pv = motion_get(&g_pulse);
    if (id == g_pulse_key && pv > 0.01f) {   /* the press lands on its key */
        SDL_Color p = th->text;
        p.a = (Uint8)(110 * pv);
        draw_rrect(r, b.x, b.y, b.w, b.h, ui_m()->key_r, p);
    }
    if (!on) ink = th->muted;
    int gs = ui_console() ? 34 : 28, gap = 12, cw = kb_keychip(NULL, f, th, 0, 0, chip), cy = b.y + b.h / 2;
    int mw = label ? font_measure(f, label, px, FONT_SEMIBOLD) : gs, x = b.x + (b.w - cw - gap - mw) / 2;
    int kx = right ? x + mw + gap : x, mx = right ? x : x + cw + gap;
    kb_keychip_on(r, f, th, kx, cy - ui_m()->keycap_h / 2, chip, st);
    if (label) font_draw(f, r, label, mx, kb_ty(cy, px), px, FONT_SEMIBOLD, ink);
    else sprite_glyph(r, glyph, gs, mx + gs / 2, cy, ink);
}

static void quiet_line(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const now_t *c, int x, int cy, int w, int px, int list) {
    int kh = ui_m()->keycap_h, v = vol_now(), away = media_remote_on();   /* away: how to get the sound back; Y stays, unnamed */
    const char *yk = away ? "R3" : "Y", *yl = away ? "Play here" : list ? "Close list" : "Music list";
    int yw = kb_keychip(NULL, f, th, 0, 0, yk) + 10 + font_measure(f, yl, px, FONT_MEDIUM), yx = x + w - yw;
    int kw = kb_keychip_on(r, f, th, yx, cy - kh / 2, yk, KEY_ALPHA);
    font_draw(f, r, yl, yx + kw + 10, kb_ty(cy, px), px, FONT_MEDIUM, th->muted);
    if (c->video) return;
    char vol[24];
    kw = kb_keychip_on(r, f, th, x, cy - kh / 2, "L2/R2", KEY_ALPHA);
    if (v <= 0) snprintf(vol, sizeof(vol), "Muted");
    else snprintf(vol, sizeof(vol), "Volume %d%%", v > 100 ? 100 : v);
    int room = yx - 16 - (x + kw + 10);
    font_draw_tnum(f, r, v > 0 && font_measure(f, vol, px, FONT_MEDIUM) > room ? vol + 7 : vol, x + kw + 10, kb_ty(cy, px), px,
                   FONT_MEDIUM, th->muted);
}

static int cap_px(int px, int max) { int v = ui_px(px); return v < max ? v : max; }

void media_card_draw(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect b, int list_open) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = ui_console(), pad = con ? 18 : 16, kh = con ? 76 : 60, tp = con ? cap_px(26, 30) : 22, sp = con ? cap_px(20, 23) : 18;
    int x = b.x + pad, w = b.w - 2 * pad, tall = b.h >= 400;
    now_t c;
    read_now(&c);
    unsigned k = hash(2166136261u, c.title);
    if (g_title_key && k != g_title_key) { motion_set(&g_slide, 1.0f); motion_to(&g_slide, 0.0f, MO_PUSH); }
    g_title_key = k;

    kb_row(r, th, b.x, b.y, b.w, b.h, 0);
    int ly = b.y + b.h - pad - ui_m()->keycap_h, ky = ly - (con ? 16 : 14) - kh, by = ky - (con ? 24 : 20);
    int th2 = tp + 8 + sp, cs = by - (con ? 18 : 14) - (b.y + pad) - (tall ? th2 + 18 : 0);
    if (cs > w) cs = w;
    int cx = tall ? b.x + (b.w - cs) / 2 : x, cy = b.y + pad, tx = tall ? x : x + cs + 18, tw = x + w - tx;
    SDL_Texture *art = c.has && !c.video ? cover(r, cs) : NULL;
    SDL_Rect d = {cx, cy, cs, cs};
    if (art) SDL_RenderCopy(r, art, NULL, &d);
    else {
        draw_rrect(r, cx, cy, cs, cs, COVER_R, th->surface_2);
        sprite_icon(r, c.video ? ICON_VIDEO : ICON_MUSIC, tall ? 64 : 32, cx + cs / 2, cy + cs / 2, th->muted);
    }
    float v = motion_get(&g_slide);
    v = v < 0 ? 0 : v;
    SDL_Color ink = c.has ? th->text : th->muted, mu = th->muted;
    ink.a = (Uint8)(ink.a * (1.0f - v)); mu.a = (Uint8)(mu.a * (1.0f - v));
    int dx = (int)(motion_dx(14) * v), ty = tall ? cy + cs + 18 : cy + (cs - th2) / 2 - 2;
    if (!c.sub[0]) ty += (sp + 8) / 2;
    if (tall) {   /* centred under the cover while it fits */
        int m = font_measure(f, c.title, tp, FONT_SEMIBOLD), m2 = font_measure(f, c.sub, sp, FONT_MEDIUM);
        font_draw_ellipsis(f, r, c.title, tx + dx + (m < tw ? (tw - m) / 2 : 0), ty, tw - dx, tp, FONT_SEMIBOLD, ink);
        font_draw_ellipsis(f, r, c.sub, tx + dx + (m2 < tw ? (tw - m2) / 2 : 0), ty + tp + 8, tw - dx, sp, FONT_MEDIUM, mu);
    } else {
        font_draw_ellipsis(f, r, c.title, tx + dx, ty, tw - dx, tp, FONT_SEMIBOLD, ink);
        font_draw_ellipsis(f, r, c.sub, tx + dx, ty + tp + 8, tw - dx, sp, FONT_MEDIUM, mu);
    }
    if (!c.has) {   /* one thing to do: pick something (not while the list for it is open) */
        if (!list_open && media_session_connected())
            key(r, f, th, (SDL_Rect){x, b.y + b.h - pad - kh, w, kh}, 1, KEY_MOD, "X", 0, "Pick music", sp + 2, 1, 0);
        return;
    }
    if (c.frac >= 0) kb_bar(r, x, by, w, 6, c.frac, th->surface_2, c.playing ? th->play : th->muted);
    int g = 10, side = (w - 2 * g) * 31 / 100, mid = w - 2 * g - 2 * side;
    key(r, f, th, (SDL_Rect){x, ky, side, kh}, 0, KEY_MOD, "L1", GLYPH_PREV, NULL, 0, 1, 0);
    key(r, f, th, (SDL_Rect){x + side + g, ky, mid, kh}, 1, KEY_PLAY, "X", c.playing ? GLYPH_PAUSE : GLYPH_PLAY, NULL, 0, 1, 0);
    key(r, f, th, (SDL_Rect){x + w - side, ky, side, kh}, 2, KEY_MOD, "R1", GLYPH_NEXT, NULL, 0, c.next, 1);
    quiet_line(r, f, th, &c, x, ly + ui_m()->keycap_h / 2, w, sp, list_open);
}
