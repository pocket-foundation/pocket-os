/* SPDX-License-Identifier: AGPL-3.0-only */
/* The small moves of the new Console UI: time, tiles, meters, clock digits (moves.h). */
#include "core/moves.h"
#include "core/dev_mode.h"
#include "core/dots.h"
#include "core/draw.h"
#include "core/hold.h"
#include "core/motion.h"
#include "core/page_move.h"
#include "core/ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LEAD 12   /* the first frame already shows something: it is drawn in the same moment as the press */

static unsigned       g_press = 1, g_seen, g_before;   /* presses; at this frame; at the one before */
static input_action_t g_act;
static int            g_held;
static unsigned       g_ran, g_frames;

/* ---- time ---- */

int mv_level(void) {
    static int snap = -1;
    if (snap < 0) snap = dev_snapshot_active() && motion_step() <= 0;
    return snap || !ui_dots() ? 2 : motion_level();
}

static int is_dir(input_action_t a) { return a == ACT_UP || a == ACT_DOWN || a == ACT_LEFT || a == ACT_RIGHT; }

void mv_press(input_action_t act) {
    static unsigned rel;
    g_held = act == g_act && is_dir(act) && rel == hold_releases();   /* the same one without a release: it repeats */
    rel = hold_releases();
    g_act = act;
    ++g_press;
    page_move_stop();
    mv_sheet_free();
}

void mv_frame(void) { motion_frame(); g_before = g_seen; g_seen = g_press; }
int  mv_pressed(void) { return g_seen != g_before; }
input_action_t mv_act(void) { return g_act; }

/* These go on when the next button is pressed: a message, a level, a clock and a heart are no answer to it. */
static int stays(int idea) { return idea == MV_BAR || idea == MV_METER || idea == MV_MINUTE || idea == MV_HEART; }

int mv_start(mv_t *m, int idea, Uint32 dur, Uint32 reduced) {
    int lv = mv_level();
    if (lv == 1) dur = reduced;
    *m = (mv_t){motion_now() - LEAD, lv > 1 || (g_held && !stays(idea)) ? 0 : dur, g_press, idea};
    if (m->dur) motion_poke();
    return m->dur > 0;
}

int mv_on(const mv_t *m) { return m->dur && (stays(m->idea) || m->press == g_press) && motion_now() - m->t0 < m->dur; }

float mv_at(mv_t *m) {
    if (!mv_on(m)) { m->dur = 0; return 1; }
    motion_poke();
    g_ran |= 1u << m->idea;
    ++g_frames;
    return (float)(motion_now() - m->t0) / (float)m->dur;
}

void mv_seen(int idea, int runs) { if (runs) { motion_poke(); g_ran |= 1u << idea; ++g_frames; } }

void mv_report(void) {
    static const char *const k_name[MV_IDEAS] = {"fill", "page", "bar", "cover", "meter", "side", "menu", "heart", "edge", "minute"};
    if (motion_step() <= 0) return;
    fprintf(stderr, "[moves]");
    for (int i = 0; i < MV_IDEAS; ++i) if (g_ran >> i & 1u) fprintf(stderr, " %s", k_name[i]);
    fprintf(stderr, "; drawn %u times; still for %u ms\n", g_frames, motion_quiet_ms());
}

/* ---- clip ---- */

int mv_clip(SDL_Renderer *r, SDL_Rect q, mv_clip_t *c) {
    c->had = SDL_RenderIsClipEnabled(r);
    SDL_RenderGetClipRect(r, &c->was);
    if (c->had && !SDL_IntersectRect(&c->was, &q, &q)) return 0;
    SDL_RenderSetClipRect(r, &q);
    return q.w > 0 && q.h > 0;
}

void mv_unclip(SDL_Renderer *r, const mv_clip_t *c) { SDL_RenderSetClipRect(r, c->had ? &c->was : NULL); }

int mv_shows(SDL_Renderer *r, SDL_Rect q) {
    SDL_Rect c;
    SDL_RenderGetClipRect(r, &c);
    return !SDL_RenderIsClipEnabled(r) || SDL_HasIntersection(&c, &q);
}

/* ---- tiles ---- */

static Uint64 bit(int id) { return id >= 0 && id < 64 ? (Uint64)1 << id : 0; }

void mv_flow_see(mv_flow_t *f, int chosen, input_action_t dir, int lean) {
    unsigned now = motion_frames();
    if (f->frame == now) return;
    int quiet = kb_focus_suppressed(), go = f->frame == now - 1 && mv_pressed() && !quiet && !f->quiet && is_dir(dir), was = f->to;
    f->frame = now;
    f->quiet = quiet;
    if (chosen == was && !(go && lean)) return;
    f->left |= bit(f->from) | bit(was) | bit(chosen);
    f->from = was;
    f->to = chosen;
    f->dir = dir;
    f->m.dur = 0;
    if (go) mv_start(&f->m, chosen == was ? MV_EDGE : f->idea, chosen == was ? 120 : f->idea == MV_COVER ? 100 : 110, 0);
}

float mv_flow_part(mv_flow_t *f, int id) {
    float in = id == f->to && !f->quiet;
    if (f->quiet || f->from == f->to || (id != f->to && id != f->from) || !mv_on(&f->m)) return in;
    float k = motion_ease(mv_at(&f->m));
    return id == f->to ? k : 1 - k;
}

void mv_flow_tile(SDL_Renderer *r, mv_flow_t *f, int id, SDL_Rect q, mv_tile_fn draw, void *ud) {
    int foc = id == f->to && !f->quiet;
    if (f->quiet || (id != f->to && id != f->from) || !mv_on(&f->m)) { draw(ud, id, q, foc); return; }
    float t = mv_at(&f->m);
    f->left |= bit(id);
    if (f->from == f->to) {   /* against the edge */
        int d = (int)(5 * sinf(t * 3.14159f) + 0.5f);
        q.x += f->dir == ACT_RIGHT ? d : f->dir == ACT_LEFT ? -d : 0;
        q.y += f->dir == ACT_DOWN ? d : f->dir == ACT_UP ? -d : 0;
        draw(ud, id, q, foc);
        return;
    }
    /* The fill comes in at the side it was sent from and goes out at the other. */
    int in = id == f->to, side = f->dir == ACT_LEFT || f->dir == ACT_RIGHT, far = (f->dir == ACT_RIGHT || f->dir == ACT_DOWN) != in;
    float k = motion_ease(t);
    SDL_Rect part = q;
    mv_clip_t c;
    if (!in) k = 1 - k;
    if (side) { part.w = (int)((float)q.w * k + 0.5f); if (far) part.x += q.w - part.w; }
    else { part.h = (int)((float)q.h * k + 0.5f); if (far) part.y += q.h - part.h; }
    draw(ud, id, q, 0);
    if (part.w < 1 || part.h < 1) return;
    if (mv_clip(r, part, &c)) { draw(ud, id, q, 1); mv_unclip(r, &c); }
}

int mv_flow_damage(mv_flow_t *f, SDL_Rect (*rect)(int id), SDL_Rect *out, int max) {
    Uint64 v = f->left;
    int n = 0;
    if (mv_on(&f->m)) v |= bit(f->from) | bit(f->to);
    f->left = 0;   /* drawing says which are still on their way */
    for (int id = 0; v; ++id, v >>= 1) {
        if (!(v & 1)) continue;
        SDL_Rect q = rect(id);
        q.x -= 6; q.y -= 6; q.w += 12; q.h += 12;   /* the air around it: room to lean */
        if (n == max) SDL_UnionRect(&out[n - 1], &q, &out[n - 1]);
        else out[n++] = q;
    }
    return n;
}

/* ---- meters ---- */

#define METERS 24
static struct { int id, n, from, to; Uint32 each, gap; unsigned frame; mv_t m; } g_me[METERS];

static void columns(SDL_Renderer *r, const mv_meter_t *m, int a, int b, SDL_Color c) {
    if (b > a) dots_field(r, m->x + (int)((float)a * m->p + 0.5f), m->y, b - a, m->rows, (b - a) * m->rows, m->p, m->size, c, c);
}

int mv_meter(SDL_Renderer *r, int id, const mv_meter_t *m, int n, Uint32 each) {
    int at = 0;
    unsigned now = motion_frames();
    for (int i = 0; i < METERS; ++i) {
        if (g_me[i].id == id) { at = i; break; }
        if (g_me[i].frame < g_me[at].frame) at = i;
    }
    if (g_me[at].id != id) { memset(&g_me[at], 0, sizeof(g_me[at])); g_me[at].id = id; }
    if (g_me[at].frame != now) {
        int was = g_me[at].n, d = abs(n - was);
        if (g_me[at].frame != now - 1) g_me[at].m.dur = 0;
        else if (d) {   /* from what it was, whatever was still on its way */
            g_me[at].from = was; g_me[at].to = n; g_me[at].each = each;
            g_me[at].gap = d < 2 ? 0 : SDL_min(each < 100 ? 40u : 24u, 110u / (Uint32)(d - 1));
            mv_start(&g_me[at].m, MV_METER, each + g_me[at].gap * (Uint32)(d - 1), 0);
        }
        g_me[at].frame = now;
        g_me[at].n = n;
    }
    if (!mv_on(&g_me[at].m)) return 0;
    float el = mv_at(&g_me[at].m) * (float)g_me[at].m.dur;
    int up = g_me[at].to > g_me[at].from, lo = up ? g_me[at].from : g_me[at].to, hi = up ? g_me[at].to : g_me[at].from;
    columns(r, m, 0, SDL_min(lo, m->full), m->on);   /* what does not change looks as it does at rest */
    columns(r, m, m->full, lo, m->hot);
    columns(r, m, hi, m->cols, m->off);
    for (int i = lo; i < hi; ++i) {
        float k = motion_ease((el - (float)((Uint32)(up ? i - lo : hi - 1 - i) * g_me[at].gap)) / (float)g_me[at].each), dot = m->p * m->size;
        if (!up) k = 1 - k;
        for (int j = 0; j < m->rows; ++j) {
            int cx = m->x + (int)(((float)i + 0.5f) * m->p + 0.5f), cy = m->y + (int)(((float)j + 0.5f) * m->p + 0.5f);
            if (k < 1) draw_disc(r, cx, cy, (int)(dot + 0.5f), m->off);
            if (k > 0) draw_disc(r, cx, cy, (int)(dot * (0.25f + 0.75f * k) + 0.5f), i < m->full ? m->on : m->hot);
        }
    }
    return 1;
}

/* ---- the minute ---- */

static struct { char was[8], s[8]; unsigned frame; mv_t m; } g_dig[MV_D_COUNT];

int  mv_digits_on(int id) { return mv_on(&g_dig[id].m); }
void mv_digits_kept(int id) { if (g_dig[id].frame == motion_frames() - 1) g_dig[id].frame = motion_frames(); }

void mv_digits(SDL_Renderer *r, int id, const char *s, int x, int y, float p, SDL_Color c, int al) {
    unsigned now = motion_frames();
    if (g_dig[id].frame != now) {
        int next = g_dig[id].frame == now - 1;
        g_dig[id].frame = now;
        if (!next) g_dig[id].m.dur = 0;
        if (strncmp(g_dig[id].s, s, sizeof(g_dig[id].s) - 1) != 0) {
            memcpy(g_dig[id].was, g_dig[id].s, sizeof(g_dig[id].was));
            snprintf(g_dig[id].s, sizeof(g_dig[id].s), "%s", s);
            if (next) mv_start(&g_dig[id].m, MV_MINUTE, 260, 0);
        }
    }
    if (mv_on(&g_dig[id].m)) dots_change(r, g_dig[id].was, s, x, y, p, c, al, mv_at(&g_dig[id].m));
    else dots_text(r, s, x, y, p, c, al);
}
