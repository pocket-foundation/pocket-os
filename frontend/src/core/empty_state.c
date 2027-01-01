/* SPDX-License-Identifier: AGPL-3.0-only */
#include "core/empty_state.h"
#include "core/kb.h"
#include "core/dkit.h"
#include "core/fun.h"
#include "core/sprite.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

/* Keybed empty state (docs/pocketos-v3-te-mock.html S.empty): a tonal "track"
 * well holding one ink line illustration, a title, a muted body and
 * at most one blue primary key (focused: A confirms it). No borders. */

#define ES_MAX_LINES 3
#define ES_LINE_MAX  128

/* Chrome copy as a sentence, but keeps words containing '/' (filesystem paths
 * such as /mnt/ROMS/GBA are case-sensitive) in their original case. */
static void sentence_keep_paths(char *dst, size_t n, const char *src) {
    kb_sentence(dst, n, src);
    for (size_t i = 0; dst[i];) {
        size_t j = i;
        while (dst[j] && dst[j] != ' ') ++j;
        if (memchr(dst + i, '/', j - i)) memcpy(dst + i, src + i, j - i);
        i = dst[j] ? j + 1 : j;
    }
}

static int split_lines(const char *body, char out[ES_MAX_LINES][ES_LINE_MAX]) {
    int n = 0;
    if (!body || !body[0]) return 0;
    const char *p = body;
    while (*p && n < ES_MAX_LINES) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (len >= ES_LINE_MAX) len = ES_LINE_MAX - 1;
        char tmp[ES_LINE_MAX];
        memcpy(tmp, p, len);
        tmp[len] = '\0';
        sentence_keep_paths(out[n], ES_LINE_MAX, tmp);
        ++n;
        if (!nl) break;
        p = nl + 1;
    }
    return n;
}

/* Console type is bigger than the copy was written for: a line wider than
 * maxw breaks at the last space that fits (each line at most once more). */
static int rewrap(font_ctx_t *f, char lines[][ES_LINE_MAX], int n, int cap, int px, int maxw) {
    for (int i = 0; i < n && n < cap; ++i) {
        if (font_measure(f, lines[i], px, FONT_REGULAR) <= maxw) continue;
        char *best = NULL;
        for (char *sp = strchr(lines[i], ' '); sp; sp = strchr(sp + 1, ' ')) {
            *sp = '\0';
            int ok = font_measure(f, lines[i], px, FONT_REGULAR) <= maxw;
            *sp = ' ';
            if (!ok) break;
            best = sp;
        }
        if (!best) continue;
        memmove(lines[i + 2], lines[i + 1], (size_t)(n - i - 1) * ES_LINE_MAX);
        *best = '\0';
        snprintf(lines[i + 1], ES_LINE_MAX, "%s", best + 1);
        ++n;
    }
    return n;
}

/* Phosphor codepoint (legacy caller vocabulary) -> Keybed sprite. */
typedef struct { int app; int util; } es_art_t;
static es_art_t art_for(uint32_t cp) {
    switch (cp) {
    case PH_MUSIC: case PH_PLAY: case PH_PAUSE: case PH_SPEAKER: return (es_art_t){APPICON_MUSIC, -1};
    case PH_VIDEO:                return (es_art_t){APPICON_VIDEO, -1};
    case PH_GAMEPAD:              return (es_art_t){APPICON_GAMES, -1};
    case PH_BOOK:                 return (es_art_t){APPICON_READER, -1};
    case PH_IMAGE:                return (es_art_t){APPICON_PHOTOS, -1};
    case PH_SEARCH:               return (es_art_t){APPICON_SEARCH, -1};
    case PH_GEAR: case PH_SLIDERS: return (es_art_t){APPICON_SETTINGS, -1};
    case PH_WIFI:                 return (es_art_t){-1, ICON_WIFI};
    case PH_HARD_DRIVE:           return (es_art_t){-1, ICON_SD};
    case PH_HEART:                return (es_art_t){-1, ICON_STAR};
    case PH_BATTERY:              return (es_art_t){-1, ICON_BATT};
    case PH_LIST:                 return (es_art_t){-1, ICON_LIST};
    case PH_PLUS:                 return (es_art_t){-1, ICON_PLUS};
    default:                      return (es_art_t){APPICON_FILES, -1};
    }
}

static void draw_art(SDL_Renderer *r, const theme_t *th, uint32_t cp, int cx, int cy, int px) {
    es_art_t a = art_for(cp);
    if (a.app >= 0) {
        sprite_appicon_colors_t c = {
            .ink = th->icon_line, .detail = th->icon_ink, .fill = th->icon_body, .fill_alt = th->surface_2,
            .accent = {th->icon_line, th->accent_ink, th->esc_ink, th->play, th->danger, th->icon_esc},
        };
        sprite_appicon(r, a.app, px, cx - px / 2, cy - px / 2, &c);
    } else {
        sprite_icon(r, a.util, 32, cx, cy, th->text);
    }
}

/* By the word in the key's label, without its first letter (it may be a capital). */
static int action_icon(const char *a) {
    if (strstr(a, "ile")) return ICON_FILES;
    if (strstr(a, "etting")) return ICON_SETTINGS;
    if (strstr(a, "earch")) return ICON_SEARCH;
    if (strstr(a, "helf")) return ICON_READER;
    if (strstr(a, "ame")) return ICON_GAMES;
    if (strstr(a, "usic")) return ICON_MUSIC;
    return -1;
}

/* v5 console: an original flat drawing for the common empties. */
static int ill_for(uint32_t cp) {
    switch (cp) {
    case PH_MUSIC: case PH_PLAY: case PH_PAUSE: case PH_SPEAKER: return ILL_MUSIC;
    case PH_GAMEPAD: return ILL_GAMES;
    case PH_IMAGE:   return ILL_PHOTOS;
    case PH_WIFI:    return ILL_WIFI;
    default:         return ILL_NONE;
    }
}

/* The same places as big dot pictures (core/dots_art.c). */
static const char *art_name(uint32_t cp) {
    switch (cp) {
    case PH_MUSIC: case PH_PLAY: case PH_PAUSE: case PH_SPEAKER: return "music";
    case PH_VIDEO:      return "video";
    case PH_GAMEPAD:    return "games";
    case PH_BOOK:       return "books";
    case PH_IMAGE:      return "photos";
    case PH_SEARCH:     return "search";
    case PH_WIFI:       return "wifi";
    case PH_HARD_DRIVE: return "card";
    case PH_HEART:      return "heart";
    case PH_LIST:       return "queue";
    default:            return "folder";
    }
}

void empty_state_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th,
                        int x, int y, int w, int h, const empty_state_t *es) {
    empty_state_render_art(r, f, th, x, y, w, h, es, NULL);
}

void empty_state_render_art(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w, int h,
                            const empty_state_t *es, int (*pic)(SDL_Renderer *r, SDL_Rect box)) {
    if (!r || !f || !th || !es || w <= 0 || h <= 0) return;
    if (ui_dots()) {   /* one tile: the words in dots, a picture in dots; the hint bar names the button */
        char body[ES_MAX_LINES * ES_LINE_MAX];
        snprintf(body, sizeof(body), "%s", es->body ? es->body : "");
        for (char *p = body; *p; ++p) if (*p == '\n') *p = ' ';   /* it breaks where it fits */
        dk_empty(&(dk_t){r, f, th}, (SDL_Rect){x, y, w, h}, art_name(es->icon), es->title ? es->title : "", body);
        return;
    }

    int compact = (h < 320 || w < 420);
    int pw = compact ? 120 : 240, ph = compact ? 68 : 135;
    int art = compact ? 36 : 64;
    int title_sz = compact ? 26 : 30;
    int body_sz  = compact ? 18 : 20;
    int line_h   = compact ? 24 : 28;
    int gap      = compact ? 14 : 26;
    int key_h    = compact ? 52 : 60;
    int key_px = 20, hint_px = 16, well_r = compact ? 14 : 20;
    SDL_Color well = th->track;
    if (ui_console()) {   /* Roomy: 104 px icon tile, 32 / 24 px type, 84 px primary key */
        const ui_metrics_t *m = ui_m();
        pw = ph = compact ? 72 : 104;
        art = compact ? 40 : 56;
        well_r = compact ? 20 : 30;
        well = th->surface;
        title_sz = compact ? m->primary_px : m->heading_px;
        body_sz = compact ? m->meta_px : m->secondary_px;
        line_h = body_sz + body_sz / 3;
        gap = compact ? 12 : 18;
        key_h = compact ? ui_px(68) : m->key_h;
        key_px = m->primary_px;
        hint_px = m->meta_px;
    }

    int ill = ui_console() && !compact ? ill_for(es->icon) : ILL_NONE, ill_w = 0;
    if (ill) {   /* the drawing replaces the icon tile; shrink it before the text runs out of room */
        ill_w = ill == ILL_WIFI ? 140 : 240;
        while (ill_w > 120 && fun_ill_h(ill, ill_w) > h / 3) ill_w -= 20;
        pw = ill_w;
        ph = fun_ill_h(ill, ill_w);
    }
    if (pic) pw = ph = compact ? 72 : 120;
    char lines[ES_MAX_LINES * 2][ES_LINE_MAX];
    int nlines = split_lines(es->body, lines);
    if (ui_console()) nlines = rewrap(f, lines, nlines, ES_MAX_LINES * 2, body_sz, w - 48);
    char title[ES_LINE_MAX], action[ES_LINE_MAX], hint[ES_LINE_MAX];
    title[0] = action[0] = hint[0] = '\0';
    if (es->title)  kb_sentence(title, sizeof(title), es->title);
    if (es->action) kb_sentence(action, sizeof(action), es->action);
    /* "[A] ..." key vocabulary belongs to the hint bar; only plain notes show. */
    if (es->hint && es->hint[0] != '[') kb_sentence(hint, sizeof(hint), es->hint);

    int total = ph
              + (title[0] ? gap + title_sz : 0)
              + (nlines > 0 ? (compact ? 8 : 12) + nlines * line_h : 0)
              + (action[0] ? gap + (ui_console() ? 12 : 0) + key_h : 0)
              + (hint[0] ? 18 + hint_px : 0);
    int cx = x + w / 2;
    int cy = y + (h - total) / 2;
    if (cy < y + 8) cy = y + 8;

    if (pic && pic(r, (SDL_Rect){cx - pw / 2, cy, pw, ph})) { }
    else if (ill && !pic) fun_ill(r, th, ill, cx - pw / 2, cy, ill_w);
    else {
        draw_rrect(r, cx - pw / 2, cy, pw, ph, well_r, well);
        draw_art(r, th, es->icon, cx, cy + ph / 2, art);
    }

    int ty = cy + ph;
    if (title[0]) {
        ty += gap;
        if (font_measure(f, title, title_sz, FONT_SEMIBOLD) <= w - 48)
            font_draw_center(f, r, title, cx, ty, title_sz, FONT_SEMIBOLD, th->text);
        else
            font_draw_ellipsis(f, r, title, x + 24, ty, w - 48, title_sz, FONT_SEMIBOLD, th->text);
        ty += title_sz;
    }
    if (nlines > 0) {
        ty += compact ? 8 : 12;
        for (int i = 0; i < nlines; ++i, ty += line_h)
            font_draw_center(f, r, lines[i], cx, ty, body_sz, FONT_REGULAR, th->muted);
    }
    if (action[0]) {
        ty += ui_console() ? gap + 12 : gap;   /* console: room for the 5 px ring + 4 px gap */
        int ic = action_icon(action);
        int tw = font_measure(f, action, key_px, FONT_SEMIBOLD), isz = key_px > 20 ? 28 : 24, igap = isz + 10;
        int kw = tw + 56 + (ic >= 0 ? igap : 0);
        if (kw < 200) kw = 200;
        if (kw > w - 32) kw = w - 32;
        int kx = cx - kw / 2;
        SDL_Color lg = kb_key(r, th, kx, ty, kw, key_h, KEY_PRI, 1);
        int cw = tw + (ic >= 0 ? igap : 0), lx = cx - cw / 2;
        if (ic >= 0) { sprite_icon(r, ic, isz, lx + isz / 2, ty + key_h / 2, lg); lx += igap; }
        font_draw(f, r, action, lx, kb_ty(ty + key_h / 2, key_px), key_px, FONT_SEMIBOLD, lg);
        ty += key_h;
    }
    if (hint[0]) {
        ty += 18;
        font_draw_center(f, r, hint, cx, ty, hint_px, FONT_MEDIUM, th->muted);
    }
}
