/* SPDX-License-Identifier: AGPL-3.0-only */
/* System names, marks, names cut where they differ, and the letters of a list, for Games in the new look (games_dots.h). */
#include "domains/games/games_dots.h"
#include "core/dots.h"
#include "core/draw.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/motion.h"
#include "core/moves.h"
#include "core/ui.h"
#include "domains/games/games_about.h"
#include "domains/games/games_browse.h"
#include "domains/games/games_dash.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_icons.h"
#include "domains/games/games_letters.h"
#include "domains/games/games_look.h"
#include "domains/games/games_marks.h"
#include "domains/games/games_sysgrid.h"

#include <stdio.h>
#include <string.h>

/* ---- systems ---- */

const char *gd_tag(int con) {
    if (con < 0) return "";
    return strcmp(games_lib_console(con)->folder, "pico8") ? games_icon_text(con) : "P8";   /* no dash in this face */
}

void gd_tag_big(const dk_t *k, const char *tag, int x, int y, float p, SDL_Color ink) {
    for (int i = 0; tag[i]; ++i) dots_field(k->r, x + (int)((float)(6 * i) * p + 0.5f), y, 5, 7, 0, p, 0.62f, ink, k->th->track);
    dots_caps(k->r, tag, x, y, p, ink, DOTS_LEFT);
}

void gd_tag_box(SDL_Renderer *r, const theme_t *th, SDL_Rect q, int rad, int con) {
    const char *t = gd_tag(con);
    float p = (float)q.w * 0.6f / (float)(6 * (int)strlen(t) - 1);
    if (p > (float)q.h / 18) p = (float)q.h / 18;
    draw_rrect(r, q.x, q.y, q.w, q.h, rad, th->surface_2);
    dots_caps(r, t, q.x + q.w / 2, q.y + (q.h - (int)(7 * p)) / 2, p, th->muted, DOTS_CENTER);
}

/* ---- page ---- */

const char *gd_meta(int tab, int sel, int n) {
    static char m[32];
    if (games_sysgrid_shown()) return gd_shelf_meta(tab);
    if (games_wall_tab_con(tab) == WALL_TAB_TIME) return games_dash_meta();
    if (n < 1) return NULL;
    snprintf(m, sizeof(m), "%d of %d", sel + 1, n);
    return m;
}

/* ---- words ---- */

static int same(const char *a, const char *b) { int n = 0; while (a[n] && a[n] == b[n]) ++n; return n; }

void gd_tail(const wall_ref_t *refs, int n, int i, char *out, size_t cap) {
    const char *t = games_wall_rom(&refs[i])->title;
    int k = 0, l = (int)strlen(t);
    out[0] = '\0';
    for (int d = -1; d <= 1; d += 2) {   /* the longer of the two beginnings: only what differs */
        if (i + d < 0 || i + d >= n) continue;
        int s = same(t, games_wall_rom(&refs[i + d])->title);
        if (s > 10 && s > k) k = s;
    }
    if (!k) return;
    if (k > l - 1) k = l - 1;
    while (k > 0 && t[k] != ' ') --k;
    if (k > 0) ++k;
    if (k > 5 && l - k < 34) snprintf(out, cap, "%s", t + k);
}

/* One letter less, never half of one, and no space at the end. */
static size_t back(const char *s, size_t l) {
    do --l; while (l > 0 && ((unsigned char)s[l] & 0xC0) == 0x80);
    while (l > 0 && s[l - 1] == ' ') --l;
    return l;
}

static void join(const char *name, size_t l, const char *tail, char *out, size_t cap) { snprintf(out, cap, "%.*s\xE2\x80\xA6%s%s", (int)l, name, tail[0] ? " " : "", tail); }

void gd_line(font_ctx_t *f, const char *name, const char *tail, int px, int style, int w, char *out, size_t cap) {
    snprintf(out, cap, "%s", name);
    if (font_measure(f, out, px, style) <= w) return;
    size_t l = strlen(name) - strlen(tail);
    do { l = back(name, l); join(name, l, tail, out, cap); } while (l > 4 && font_measure(f, out, px, style) > w);
}

void gd_lines(font_ctx_t *f, const char *name, const char *tail, int px, int w, int lines, char *out, size_t cap) {
    const SDL_Color c = {0, 0, 0, 0};
    snprintf(out, cap, "%s", name);
    if (!tail[0]) return;   /* the ellipsis of the last line is all it needs */
    size_t l = strlen(name) - strlen(tail);
    while (l > 4 && kb_wrap(NULL, f, out, 0, 0, w, px, px, lines + 1, FONT_SEMIBOLD, c) > lines) { l = back(name, l); join(name, l, tail, out, cap); }
}

/* ---- marks ---- */

static const struct { const char *pic; float p; } MARK[3] = {{"play", 2.1f}, {"heart", 2.1f}, {"tick", 2.0f}};
static int has(const game_rom_t *rom, int i) { return i == 0 ? games_has_spot(rom) : i == 1 ? rom->favorite : rom->finished; }

int gd_marks_row(const dk_t *k, const game_rom_t *rom, int rx, int cy, SDL_Color c) {
    for (int i = 0; i < 3; ++i) if (has(rom, i)) { dots_pic(k->r, MARK[i].pic, rx - 14, cy, MARK[i].p, c, DOTS_CENTER); rx -= 34; }
    return rx;
}

/* The heart of the chosen game: it fills from its tip, row by row, and shrinks away. 1 = there is one to show. */
static mv_t g_beat;
static int  g_loved;

static int heart(const game_rom_t *rom) {
    static Uint32 who;
    static unsigned seen;
    Uint32 k = glook_hash(rom->path, 5);
    unsigned now = motion_frames();
    if (seen != now) {
        int same = who == k && seen == now - 1;
        if (!same) g_beat.dur = 0;
        else if (g_loved != rom->favorite) mv_start(&g_beat, MV_HEART, rom->favorite ? 210 : 110, 0);
        who = k; seen = now; g_loved = rom->favorite;
    }
    return g_loved || mv_on(&g_beat);
}

static void beat(const dk_t *k, int rx, int y, int foc) {
    float t = mv_at(&g_beat), ms = t * (float)g_beat.dur, size[8], a = g_loved ? t * 4 : t < 0.6f ? 1 : 1 - (t - 0.6f) / 0.4f;
    SDL_Color c = foc ? k->th->inv_fill : k->th->bg;
    c.a = (Uint8)(255 * (a > 1 ? 1 : a));
    draw_rrect(k->r, rx, y, 28, 28, 10, c);
    for (int j = 0; j < 8; ++j) size[j] = g_loved ? motion_ease((ms - (float)((7 - j) * 18)) / 80) : 1 - motion_ease(ms / 80);
    dots_pic_rows(k->r, "heart", rx + 14, y + 14, MARK[1].p, foc ? k->th->inv_fg : k->th->text, size, 8);
}

void gd_marks_pic(const dk_t *k, const game_rom_t *rom, int rx, int y, int foc, int fav, int chosen) {
    int shown = chosen && fav && heart(rom);
    for (int i = 0; i < 3; ++i) {
        if (i == 1 ? !fav || (!rom->favorite && !shown) : !has(rom, i)) continue;
        rx -= 28;
        if (i == 1 && chosen && mv_on(&g_beat)) { beat(k, rx, y, foc); rx -= 4; continue; }
        draw_rrect(k->r, rx, y, 28, 28, 10, foc ? k->th->inv_fill : k->th->bg);
        dots_pic(k->r, MARK[i].pic, rx + 14, y + 14, MARK[i].p, foc ? k->th->inv_fg : k->th->text, DOTS_CENTER);
        rx -= 4;
    }
}

/* ---- letters ---- */

static const char *letter(int b) {
    static char s[28][2];
    s[b][0] = b == 0 || b == 27 ? '#' : (char)('A' + b - 1);
    return s[b];
}

const gd_letters_t *gd_letters(const wall_ref_t *refs, int n, int sel, int *cur) {
    static gd_letters_t L;
    static int      at[28], ln = -1, lcon, lidx;
    static unsigned gen, rev;
    int tidx = n ? refs[n - 1].con * 5000 + refs[n - 1].idx : 0, con = n ? refs[0].con * 5000 + refs[0].idx : 0;
    if (ln != n || lcon != con || lidx != tidx || gen != games_lib_gen() || rev != games_marks_rev()) {   /* another list */
        ln = n; lcon = con; lidx = tidx; gen = games_lib_gen(); rev = games_marks_rev();
        L.n = 0;
        for (int i = 0, last = -1; i < n; ++i) {
            int b = games_letters_bucket(&refs[i]);
            if (b == last) { ++L.count[L.n - 1]; continue; }
            if (b < last || L.n == 28) { L.n = 0; break; }
            last = b;
            at[L.n] = i; L.count[L.n] = 1; L.name[L.n++] = letter(b);
        }
    }
    *cur = 0;
    while (*cur < L.n - 1 && at[*cur + 1] <= sel) ++*cur;
    return &L;
}

void gd_jump(const dk_t *k, SDL_Rect q, const wall_ref_t *refs, int n, int sel) {
    int cur;
    const gd_letters_t *l = gd_letters(refs, n, sel, &cur);
    if (!l->n) return;
    float p = (float)q.h * 0.66f / 7;
    if (p > 52) p = 52;
    char s[24];
    snprintf(s, sizeof(s), l->count[cur] == 1 ? "1 game" : "%d games", l->count[cur]);
    dk_tile(k, q);
    if (!strcmp(l->name[cur], "#")) dots_text(k->r, "#", q.x + q.w / 2, q.y + (q.h - (int)(8 * p)) / 2 - 26, p, k->th->text, DOTS_CENTER);
    else gd_tag_big(k, l->name[cur], q.x + (q.w - (int)(5 * p)) / 2, q.y + (q.h - (int)(7 * p)) / 2 - 26, p, k->th->text);
    int px = ui_px(24);
    font_draw_center(k->f, k->r, s, q.x + q.w / 2, kb_ty(q.y + q.h - 36, px), px, FONT_MEDIUM, k->th->text);
    if (cur > 0) dots_text(k->r, l->name[cur - 1], q.x + 26, q.y + 28, 4, k->th->muted, DOTS_LEFT);
    if (cur < l->n - 1) dots_text(k->r, l->name[cur + 1], q.x + q.w - 26, q.y + 28, 4, k->th->muted, DOTS_RIGHT);
}
