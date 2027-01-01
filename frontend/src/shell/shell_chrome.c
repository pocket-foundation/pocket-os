/* SPDX-License-Identifier: AGPL-3.0-only */
/* Keybed shell chrome: top band, hint bar, quick sheet (docs/pocketos-v3-te-mock.html). */
#include "shell/shell_priv.h"
#include "domains/home/home_screen.h"
#include "domains/media/media_session.h"
#include "domains/settings/settings_net.h"
#include "domains/settings/settings_screen.h"
#include "domains/settings/settings_usb.h"
#include "core/audio_out.h"
#include "core/clock.h"
#include "core/fun.h"
#include "core/kb.h"
#include "core/prefs.h"
#include "core/logo.h"
#include "core/sprite.h"
#include "core/sys_hw.h"
#include "core/ui.h"
#include "core/wallpaper.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

/* Shared baseline of index, title and crumb: 45 in the 70 px modern band,
 * 50 in the 76 px console band. */
#define BAND_BASELINE (ui_console() ? 50 : 45)

/* Domain heads -> mock numbering (01 music ... 09 settings). */
static const struct { const char *head, *title, *ix; } k_heads[] = {
    {"music", "Music", "01"},   {"videos", "Video", "02"}, {"video", "Video", "02"},
    {"games", "Games", "03"},   {"ebook", "Reader", "04"}, {"reader", "Reader", "04"},
    {"photos", "Photos", "05"}, {"files", "Files", "06"},  {"recent", "Recent", "07"},
    {"search", "Search", "08"}, {"settings", "Settings", "09"},
};

/* Splits "Head / rest" into an index, a title and a "/ rest" crumb. */
static void band_title(const char *loc, const char **ix,
                       char *title, size_t tn, char *crumb, size_t cn) {
    char head[48];
    const char *sep = strstr(loc, " / ");
    size_t hl = sep ? (size_t)(sep - loc) : strlen(loc);
    if (hl >= sizeof(head)) hl = sizeof(head) - 1;
    memcpy(head, loc, hl); head[hl] = '\0';
    kb_lower(title, tn, head);
    *ix = NULL;
    crumb[0] = '\0';
    const char *rest = sep ? sep + 3 : NULL;
    if (strcmp(title, "home") == 0 && rest && strcmp(rest, "Recent") == 0) {
        snprintf(title, tn, "recent");
        rest = NULL;
    }
    for (size_t i = 0; i < sizeof(k_heads) / sizeof(k_heads[0]); ++i)
        if (strcmp(title, k_heads[i].head) == 0) { snprintf(title, tn, "%s", k_heads[i].title); *ix = k_heads[i].ix; break; }
    if (!*ix) kb_sentence(title, tn, title);
    if (rest && rest[0]) {
        snprintf(crumb, cn, "/ %s", rest);
    }
}

/* Home brand in the top bar: the badge mark (5/8 of the bar) and the art
 * lettering at the band title size, both centred on the bar. */
void shell_brand_geom(SDL_Rect *mark, SDL_Rect *word) {
    const ui_metrics_t *m = ui_m();
    int mh = m->topbar_h * 5 / 8, wh = m->band_title_px * 6 / 7;
    int mw = logo_width(LOGO_MARK, mh);
    *mark = (SDL_Rect){28, (m->topbar_h - mh) / 2, mw > 0 ? mw : mh, mh};
    *word = (SDL_Rect){mark->x + mark->w + 10, (m->topbar_h - wh) / 2, logo_width(LOGO_WORDMARK, wh), wh};
}

static SDL_Texture *g_swall_tex, *g_swall_dim;
static int          g_swall_id = -1;
static unsigned     g_swall_gen;

void shell_wall_shutdown(void) {
    if (g_swall_tex) { SDL_DestroyTexture(g_swall_tex); g_swall_tex = NULL; }
    if (g_swall_dim) { SDL_DestroyTexture(g_swall_dim); g_swall_dim = NULL; }
    g_swall_id = -1;
}

/* Inner screens: the wallpaper dimmed, its top blended into the picture's own
 * mean tone so props in it (the hills moon, a face in a photo) never sit behind
 * tabs, counts or tiles; the bottom keeps its shapes. Baked once per wallpaper,
 * so a frame is one copy. */
#define WALL_FLAT_END 380   /* rows above: the flat mean tone */
#define WALL_PIC_FROM 560   /* rows below: the dimmed picture as is */
static void wall_bake_dim(uint32_t *px) {
    static const unsigned mul[3] = {104, 106, 120};   /* r g b, of 255 */
    unsigned long long sum[3] = {0, 0, 0};
    for (size_t i = 0; i < (size_t)SCREEN_W * SCREEN_H; ++i) {
        uint32_t c = px[i], o = 0xFF000000u;
        for (int k = 0; k < 3; ++k) {
            unsigned v = ((c >> (16 - 8 * k)) & 255u) * mul[k] / 255u;
            if (i < (size_t)SCREEN_W * WALL_PIC_FROM) sum[k] += v;
            o |= v << (16 - 8 * k);
        }
        px[i] = o;
    }
    unsigned mean[3];
    for (int k = 0; k < 3; ++k) mean[k] = (unsigned)(sum[k] / ((unsigned long long)SCREEN_W * WALL_PIC_FROM));
    for (int y = 0; y < WALL_PIC_FROM; ++y) {
        unsigned t = y <= WALL_FLAT_END ? 0u : (unsigned)(y - WALL_FLAT_END) * 256u / (WALL_PIC_FROM - WALL_FLAT_END);
        uint32_t *row = px + (size_t)y * SCREEN_W;
        for (int x = 0; x < SCREEN_W; ++x) {
            uint32_t c = row[x], o = 0xFF000000u;
            for (int k = 0; k < 3; ++k) {
                unsigned v = (c >> (16 - 8 * k)) & 255u;
                o |= ((v * t + mean[k] * (256u - t)) >> 8) << (16 - 8 * k);
            }
            row[x] = o;
        }
    }
}

static SDL_Texture *wall_tex_of(SDL_Renderer *r, const uint32_t *px) {
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, SCREEN_W, SCREEN_H);
    if (t) SDL_UpdateTexture(t, NULL, px, SCREEN_W * 4);
    return t;
}

void shell_render_wallpaper(app_ctx_t *ctx, SDL_Renderer *r, int dim) {
    int id = wall_current();
    unsigned gen = wall_gen();
    if (id == WALL_PLAIN || ui_dots() || (ctx->current == DOMAIN_SETTINGS && settings_plain_bg())) {   /* the picker judges pictures on the plain case colour */
        draw_rect(r, 0, 0, SCREEN_W, SCREEN_H, app_theme(ctx)->bg);
        return;
    }
    if (id != g_swall_id || gen != g_swall_gen) {   /* a picture that fails to load is not tried again every frame */
        shell_wall_shutdown();
        g_swall_id = id; g_swall_gen = gen;
        uint32_t *px = wall_pixels(id);
        if (!px && id != 1) px = wall_pixels(1);   /* damaged file: the stock picture */
        if (px) {
            g_swall_tex = wall_tex_of(r, px);
            wall_bake_dim(px);
            g_swall_dim = wall_tex_of(r, px);
            free(px);
        }
    }
    SDL_Texture *t = dim ? g_swall_dim : g_swall_tex;
    if (t) {
        SDL_Rect dst = {0, 0, SCREEN_W, SCREEN_H};
        SDL_RenderCopy(r, t, NULL, &dst);
    }
}

static int home_glass(const app_ctx_t *ctx) {
    return ctx && ui_console() && !ui_dots() && !switcher_open() &&
           !pmenu_open() && !lock_setup_open() && !clock_prompt_open();
}

/* Auto-detect whether the active Home wallpaper is dark (cached per wall_gen). */
static int wall_is_dark(void) {
    static int cached = 1, last_id = -1;
    static unsigned last_gen = 0;
    int id = wall_current();
    unsigned gen = wall_gen();
    if (id == last_id && gen == last_gen) return cached;
    last_id = id; last_gen = gen;
    uint32_t *px = wall_pixels(id);
    if (!px) { cached = 1; return 1; }
    uint64_t sum = 0, cnt = 0;
    for (int y = 0; y < 76; y += 4)
        for (int x = 0; x < SCREEN_W; x += 8) {
            uint32_t p = px[y * SCREEN_W + x];
            sum += (((p >> 16) & 255u) * 299u + ((p >> 8) & 255u) * 587u + (p & 255u) * 114u) / 1000u;
            ++cnt;
        }
    free(px);
    cached = cnt ? (sum / cnt < 145u) : 1;
    return cached;
}

static const theme_t *glass_theme(const app_ctx_t *ctx, theme_t *tmp) {
    const theme_t *th = app_theme(ctx);
    if (!home_glass(ctx)) return th;
    *tmp = *th;
    if (ctx->current != DOMAIN_HOME || wall_is_dark()) {
        tmp->text = (SDL_Color){248, 248, 252, 255};
        tmp->muted = (SDL_Color){206, 210, 220, 255};
        tmp->band = (SDL_Color){20, 22, 30, 255};
        tmp->bg = (SDL_Color){20, 22, 30, 255};
        tmp->surface = (SDL_Color){44, 48, 60, 255};
        tmp->surface_2 = (SDL_Color){58, 62, 76, 255};
    } else {
        tmp->text = (SDL_Color){24, 26, 32, 255};
        tmp->muted = (SDL_Color){72, 76, 88, 255};
        tmp->band = (SDL_Color){244, 244, 248, 255};
        tmp->bg = (SDL_Color){244, 244, 248, 255};
        tmp->surface = (SDL_Color){232, 234, 240, 255};
        tmp->surface_2 = (SDL_Color){216, 220, 228, 255};
    }
    return tmp;
}

void shell_render_topbar(app_ctx_t *ctx, SDL_Renderer *r) {
    if (shell_bare(ctx)) return;
    theme_t gth;
    const theme_t *th = glass_theme(ctx, &gth);
    font_ctx_t *f = ctx->font;
    if (!home_glass(ctx)) draw_rect(r, 0, 0, SCREEN_W, TOPBAR_H, th->band);

    /* Right cluster (drawn right to left): percentage, battery, wifi, clock, badge. */
    const ui_metrics_t *m = ui_m();
    int mid = m->topbar_h / 2, sp = m->band_status_px;
    int rx = SCREEN_W - 32, ty = kb_ty(mid, sp);
    int batt = -1, chg = 0;
    sys_hw_get_battery(&batt, &chg);
    if (batt >= 0 && m->console) {   /* v5: chunky pill with the number inside */
        rx -= fun_battery(r, f, th, rx, mid, batt, chg) + 14;
    } else if (batt >= 0) {
        char bp[16];
        snprintf(bp, sizeof(bp), "%d%%", batt);
        rx -= font_draw_tnum_right(f, r, bp, rx, ty, sp, FONT_MEDIUM, th->text) + 8;
        rx -= KB_BATTERY_W;
        kb_battery(r, th, rx, mid - KB_BATTERY_H / 2, batt, chg, th->band);
        rx -= 14;
    }
    int wifi = settings_net_bar_level();   /* -1 nothing, KB_WIFI_OFF, 0 unlit, 1..4 (network-settings.md §8.1) */
    if (wifi != -1) {
        kb_wifi(r, th, rx - KB_WIFI_SW, mid - KB_WIFI_SH / 2, wifi, 1);
        rx -= KB_WIFI_SW + 14;
    }
    int usbw = settings_usb_topbar(ctx, r, th, rx, mid);
    if (usbw > 0) rx -= usbw;
    if (audio_out_bt()) {   /* system audio on a bluetooth sink (docs/bluetooth-audio.md) */
        sprite_icon(r, ICON_PHONES, 24, rx - 12, mid, th->text);
        rx -= 24 + 14;
    }
    rx -= keys_topbar(ctx, r, rx);   /* lock / silent / dnd / performance (shell_keys.c) */
    char clk[16];
    clock_hm(clk, sizeof(clk), prefs_get()->time_24h);   /* "--:--" until the clock is set */
    rx -= font_draw_tnum_right(f, r, clk, rx, ty, sp, m->console ? font_disp(f, FD_CLOCK, FONT_BOLD) : FONT_MEDIUM,
                               th->text) + 14;
    rx -= shell_art_mark(ctx, r, rx);   /* game art job: tray glyph + percent (shell_art.c) */
    const screen_vtable_t *vt = ctx->screens[ctx->current];
    const char *badge = (vt && vt->badge) ? vt->badge(ctx) : NULL;
    if (badge && badge[0]) {
        char low[48];
        kb_sentence(low, sizeof(low), badge);
        rx -= font_draw_tnum_right(f, r, low, rx, ty, sp, FONT_MEDIUM, th->muted) + 14;
    }

    /* Left: logo + "PocketOS" on Home, otherwise "NN title / crumb". */
    const char *loc = (vt && vt->breadcrumb) ? vt->breadcrumb(ctx) : NULL;
    if (!loc && vt && vt->name && ctx->current != DOMAIN_HOME) loc = vt->name;
    if (!loc || !loc[0]) {
        SDL_Rect mk, wd;
        shell_brand_geom(&mk, &wd);
        pocket_logo_draw(r, th, mk.x, mk.y, mk.h);
        pocket_wordmark_draw(f, r, th, wd.x, wd.y, wd.h, 255);
        return;
    }
    const char *ix;
    char title[48], crumb[112];
    band_title(loc, &ix, title, sizeof(title), crumb, sizeof(crumb));
    int x = 32;
    int cp = m->band_crumb_px, tp = m->band_title_px;
    if (ix && !m->console) x += font_draw_tnum(f, r, ix, x, BAND_BASELINE - cp, cp, FONT_MEDIUM, th->muted) + 9;
    x += font_draw_spaced(f, r, title, x, BAND_BASELINE - tp, tp, font_disp(f, FD_TITLE, FONT_SEMIBOLD), th->text,
                          -0.9f) + 12;
    if (crumb[0])
        font_draw_ellipsis(f, r, crumb, x, BAND_BASELINE - cp, rx - x - 8, cp, FONT_MEDIUM, th->muted);
}

/* Parse "[Key] Label" tokens into Keybed chips (shared by shell & fullscreen HUD). */
/* One "[Key] Label" token. */
typedef struct { char key[24], lbl[40]; } hint_tok_t;

static int parse_hints(const char *p, hint_tok_t *t, int max, const char **tail) {
    int n = 0;
    *tail = NULL;
    while (*p && n < max) {
        while (*p == ' ') p++;
        if (!*p) break;
        if (*p != '[') { *tail = p; break; }
        const char *end = strchr(p + 1, ']');
        if (!end) break;
        size_t kl = (size_t)(end - (p + 1));
        if (kl >= sizeof(t[n].key)) kl = sizeof(t[n].key) - 1;
        memcpy(t[n].key, p + 1, kl); t[n].key[kl] = '\0';
        p = end + 1;
        while (*p == ' ') p++;
        const char *ls = p;
        while (*p && !(*p == ' ' && (p[1] == ' ' || p[1] == '[')) && *p != '[') p++;
        char raw[40];
        size_t ll = (size_t)(p - ls);
        while (ll > 0 && ls[ll - 1] == ' ') ll--;
        if (ll >= sizeof(raw)) ll = sizeof(raw) - 1;
        memcpy(raw, ls, ll); raw[ll] = '\0';
        kb_sentence(t[n].lbl, sizeof(t[n].lbl), raw);
        n++;
    }
    return n;
}

/* Fit levels when the hints are wider than the bar (large console text):
 * 0 as designed, 1 labels at the meta size with tighter gaps, 2 only the
 * A and B labels are kept (other keys show their caps). B never drops. */
static int keeps_label(const char *key, int level) {
    return level < 2 || strcmp(key, "A") == 0 || strcmp(key, "B") == 0 || strcmp(key, "B/F") == 0;
}

static int hints_width(font_ctx_t *f, const theme_t *th, const hint_tok_t *t, int n, int level) {
    const ui_metrics_t *m = ui_m();
    int hp = level ? m->meta_px : m->hint_px, lgap = m->console ? 10 : 9;
    int gap = level ? (m->console ? 14 : 16) : (m->console ? 20 : 22), w = 0;
    for (int i = 0; i < n; ++i) {
        w += kb_keychip(NULL, f, th, 0, 0, t[i].key);
        if (t[i].lbl[0] && keeps_label(t[i].key, level)) w += lgap + font_measure(f, t[i].lbl, hp, FONT_MEDIUM);
        if (i + 1 < n) w += gap;
    }
    return w;
}

/* Parse "[Key] Label" tokens into Keybed chips (shared by shell & fullscreen HUD). */
/* Home's recent list counts as somewhere else: B from a screen opened there lands on the list. */
int shell_b_lands_home(const app_ctx_t *ctx) { return shell_return_target(ctx) == DOMAIN_HOME && !home_recent_active(); }

const char *shell_hint_home(const app_ctx_t *ctx, const char *h) {
    static char buf[192];
    size_t n = h ? strlen(h) : 0;
    if (!shell_b_lands_home(ctx) || n < 8 || n >= sizeof(buf) || strcmp(h + n - 8, "[B] Back") != 0) return h;
    snprintf(buf, sizeof(buf), "%.*s[B] Home", (int)(n - 8), h);
    return buf;
}

void shell_draw_hints(const app_ctx_t *ctx, SDL_Renderer *r,
                      int x, int y, int max_x, const char *hint) {
    theme_t gth;
    const theme_t *th = glass_theme(ctx, &gth);
    font_ctx_t *f = ctx->font;
    const ui_metrics_t *m = ui_m();
    hint_tok_t t[12];
    const char *tail;
    int n = parse_hints(hint ? hint : "", t, 12, &tail);
    int level = 0;
    while (level < 2 && hints_width(f, th, t, n, level) > max_x - x) level++;
    int hp = level ? m->meta_px : m->hint_px, ch = m->keycap_h, lgap = m->console ? 10 : 9;
    int gap = level ? (m->console ? 14 : 16) : (m->console ? 20 : 22);
    int cy = y + 15, ty = kb_ty(cy, hp);
    for (int i = 0; i < n && x < max_x; ++i) {
        int kw = kb_keychip(NULL, f, th, 0, 0, t[i].key);
        int show = t[i].lbl[0] && keeps_label(t[i].key, level);
        int lw = show ? font_measure(f, t[i].lbl, hp, FONT_MEDIUM) : 0;
        if (x + kw + (show ? lgap + lw : 0) > max_x) break;
        kb_keychip(r, f, th, x, cy - ch / 2, t[i].key);
        x += kw;
        if (show) { font_draw(f, r, t[i].lbl, x + lgap, ty, hp, FONT_MEDIUM, th->text); x += lgap + lw; }
        x += gap;
    }
    if (tail && x < max_x) {
        char low[96];
        kb_sentence(low, sizeof(low), tail);
        font_draw_ellipsis(f, r, low, x, ty, max_x - x, hp, FONT_MEDIUM, th->muted);
    }
}

static const char *bar_hint(const app_ctx_t *ctx) {
    const screen_vtable_t *vt = ctx->screens[ctx->current];
    return ctx->quick_open ? cc_hint(ctx) : switcher_open() ? switcher_hint() : pmenu_open() ? pmenu_hint()
         : lock_setup_open() ? lock_hint() : clock_prompt_open() ? clock_prompt_hint()
         : vt && vt->hint_text ? vt->hint_text(ctx) : "[A] Open  [B] Back  [MENU] Control Center";
}

/* 0: the page is its own legend, down to the edge (the players). */
int shell_has_hintbar(const app_ctx_t *ctx) { const char *h = bar_hint(ctx); return !h || h[0]; }

void shell_render_hintbar(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = ctx->font;
    const screen_vtable_t *vt = ctx->screens[ctx->current];
    const char *hint = bar_hint(ctx);
    if (hint && !hint[0]) return;
    int top = SCREEN_H - HINTBAR_H;
    int over = ctx->current == DOMAIN_MEDIA && vt && vt->hint_text && (ctx->quick_open || (vt->modal_open && vt->modal_open(ctx)));
    if (home_glass(ctx) && !over) {
        int dark = wall_is_dark();
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        if (dark) SDL_SetRenderDrawColor(r, 16, 18, 26, 78);
        else SDL_SetRenderDrawColor(r, 248, 248, 252, 78);
        SDL_Rect hr = {0, top, SCREEN_W, HINTBAR_H};
        SDL_RenderFillRect(r, &hr);
    } else draw_rect(r, 0, top, SCREEN_W, HINTBAR_H, th->bg);
    theme_t gth;
    th = glass_theme(ctx, &gth);
    char meta[64] = "";
    const char *m = ctx->quick_open ? "Control center" : switcher_open() ? "Switch app" : pmenu_open() ? "Power"
                  : (vt && vt->hint_meta) ? vt->hint_meta(ctx) : NULL;
    if (m) snprintf(meta, sizeof(meta), "%s", m);
    int max_x = SCREEN_W - 32;
    const ui_metrics_t *um = ui_m();
    if (meta[0]) {
        int mw = font_draw_tnum_right(f, r, meta, SCREEN_W - 32, kb_ty(top + um->hintbar_h / 2, um->hint_meta_px),
                                      um->hint_meta_px, FONT_MEDIUM, th->muted);
        max_x -= mw + 22;
    }
    shell_draw_hints(ctx, r, shell_bare(ctx) ? 16 : 32, top + um->hintbar_h / 2 - 15, max_x, hint);
}
