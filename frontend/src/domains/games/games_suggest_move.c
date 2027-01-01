/* SPDX-License-Identifier: AGPL-3.0-only */
/* Where each card of "What to play" lies and how it gets there: the fan, a card that is put away or taken back, the
 * shuffle, and the step forward before a game starts (games_suggest.h). One frame is one picture made by core/tilt.c;
 * when nothing moves nothing is drawn. */
#include "domains/games/games_suggest_priv.h"
#include "core/dev_mode.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/tilt.h"
#include "core/ui.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define AHEAD  3        /* cards behind the top one */
#define PAST   2        /* cards put away that can be seen */
#define SLOTS  8
#define MOVE_MS  240
#define QUICK_MS 130    /* pressed again right away */
#define SHUF_MS  640
#define GATHER_MS 150
#define FWD_MS   120
#define STAGE_W  (ui_dots() ? SD_TW : SCREEN_W)   /* the new look: the cards lie in their tile */
#define STAGE_H  (ui_dots() ? SD_TH : KB_CONTENT_H)
#define MID_X    (ui_dots() ? 236 : SC_CX)
#define MID_Y    (ui_dots() ? 340 : SC_CY)

typedef struct { float x, y, r, o; } pose_t;    /* from the middle; o: how dark */
typedef struct {
    int    j, used, top;
    pose_t from, to;
    Uint32 t0, dur;
    float  turn;                /* 1: it starts face down */
    float  ph_from, ph_to;      /* the photo: 0 behind the card, 1 out */
    Uint32 ph_t0;
} slot_t;
static slot_t   S[SLOTS];
static Uint32   g_wall, g_shuf, g_fwd;    /* since when; 0 = no */
static struct { pick_t p; pose_t at; } g_old[AHEAD + PAST + 1];
static int      g_nold;
static uint32_t *g_px;
static SDL_Texture *g_tex;
static SDL_Renderer *g_r;
static float    g_top_scale = 1;

/* CSS cubic-bezier(x1, y1, x2, y2) at t. */
static float bezier(float t, float x1, float y1, float x2, float y2) {
    if (t <= 0) return 0;
    if (t >= 1) return 1;
    float lo = 0, hi = 1, s = t;
    for (int i = 0; i < 14; ++i) {
        s = (lo + hi) / 2;
        float q = 1 - s, x = 3 * q * q * s * x1 + 3 * q * s * s * x2 + s * s * s;
        if (x < t) lo = s; else hi = s;
    }
    float q = 1 - s;
    return 3 * q * q * s * y1 + 3 * q * s * s * y2 + s * s * s;
}

/* -1..1, the same for a card every time. */
static float lean(unsigned key, unsigned k) {
    unsigned h = (key ^ (k * 7919u + 17u)) * 16777619u;
    h ^= h >> 13; h *= 1540483477u; h ^= h >> 15;
    return (float)(h % 2001u) / 1000 - 1;
}

/* d: 0 the top card, 1.. the next ones like cards in a hand, under 0 put away at the left edge. */
static pose_t place(int d, unsigned key) {
    static const float DARK[AHEAD + 1] = {0, 0.22f, 0.38f, 0.52f};
    float a = lean(key, 1), b = lean(key, 2), k = lean(key, 3);
    if (ui_dots()) {
        static const float DIM[AHEAD + 1] = {0, 0.48f, 0.62f, 0.76f};
        if (d == 0) return (pose_t){0, 0, -3 + a, 0};
        if (d < 0) return (pose_t){-460 + a * 12, 20 + b * 16, -10 + k * 4, 0.6f};
        return (pose_t){(float)d * 54, (float)d * 6, (float)d * 6 + a, DIM[d < AHEAD ? d : AHEAD]};
    }
    if (d == 0) return (pose_t){0, 0, -1.5f + a * 0.9f, 0};
    if (d < 0) return (pose_t){-632 + a * 12, 26 + b * 20, 7 + k * 4, 0.6f};
    float t = (float)d * 4 + a * 0.7f, q = t * 3.14159265f / 180;
    return (pose_t){640 * sinf(q), 640 * (1 - cosf(q)) + b * 4 - (float)d * 9, t, DARK[d < AHEAD ? d : AHEAD]};
}

/* Pictures of a headless run: that moment of the shuffle, in ms. */
static int held(void) { const char *e = dev_snapshot_active() ? getenv("POCKETOS_DECK_AT") : NULL; return e ? atoi(e) : -1; }
static int still(void) { return motion_level() != 0 || dev_snapshot_active(); }
static float part(Uint32 t0, Uint32 dur) { return !t0 || !dur ? 1 : fminf(1, (float)(SDL_GetTicks() - t0) / (float)dur); }

static pose_t at(const slot_t *s) {
    float t = part(s->t0, s->dur), m, r;
    m = s->top ? bezier(t, 0.3f, 1.35f, 0.5f, 1) : bezier(t, 0.22f, 0.8f, 0.3f, 1);
    r = s->top ? bezier(t, 0.3f, 1.9f, 0.5f, 1) : m;
    float o = s->top ? fminf(1, t * 2) : t;
    return (pose_t){s->from.x + (s->to.x - s->from.x) * m, s->from.y + (s->to.y - s->from.y) * m, s->from.r + (s->to.r - s->from.r) * r, s->from.o + (s->to.o - s->from.o) * o};
}

static float photo(const slot_t *s) {
    Uint32 now = SDL_GetTicks();
    if (!s->ph_t0) return s->ph_to;
    float t = (float)(Sint32)(now - s->ph_t0) / (s->ph_to > 0 ? 240.0f : 90.0f);
    return s->ph_from + (s->ph_to - s->ph_from) * (s->ph_to > 0 ? bezier(t, 0.3f, 1.4f, 0.5f, 1) : fmaxf(0, fminf(1, t)));
}

/* now, never 0 (= not moving) and never ahead of the clock: 1 ms too late counts as over long ago */
static Uint32 stamp(void) { return (SDL_GetTicks() - 1) | 1u; }
static slot_t *slot(int j) { for (int i = 0; i < SLOTS; ++i) if (S[i].used && S[i].j == j) return &S[i]; return NULL; }

void sm_show(const pick_t *deck, int n, int i, sm_how_t how, int quick) {
    int a = i - PAST - 1 < 0 ? 0 : i - PAST - 1, b = i + AHEAD > n - 1 ? n - 1 : i + AHEAD;
    if (how == SM_OPEN || how == SM_TURN) memset(S, 0, sizeof(S));
    if (still()) how = SM_STAND;
    if (how == SM_WALL) { g_wall = stamp(); motion_poke(); return; }
    g_wall = 0;
    for (int k = 0; k < SLOTS; ++k) if (S[k].used && (S[k].j < a || S[k].j > b)) S[k].used = 0;
    for (int j = a; j <= b; ++j) {
        int d = j - i, fresh = how == SM_OPEN || how == SM_TURN;
        slot_t *s = slot(j);
        pose_t to = place(d, deck[j].key);
        int moves = how == SM_STAND ? 0 : fresh ? d >= 0 : how == SM_NEXT ? d >= -1 && d < AHEAD : d >= 0;
        if (!s) {
            for (s = S; s->used; ++s) {}   /* one is free: at most PAST + AHEAD + 2 are in use */
            *s = (slot_t){.j = j, .used = 1, .to = to};
            if (fresh && d >= 0) s->to = how == SM_TURN ? (pose_t){0, 0, 0, 0} : (pose_t){0, 660 + (float)d * 10, 0, to.o};
            s->turn = how == SM_TURN && !d;
        } else { s->to = at(s); s->turn = 0; }
        float was = photo(s);
        s->from = s->to;
        s->to = to;
        s->top = d == 0;
        s->dur = quick ? QUICK_MS : fresh ? 260 + (Uint32)(d > 0 ? d : 0) * 30 : MOVE_MS;
        s->t0 = moves ? stamp() : 0;
        s->ph_from = was;
        s->ph_to = d == 0;
        s->ph_t0 = still() || how == SM_STAND ? 0 : (SDL_GetTicks() + (d == 0 ? 100 : 0)) | 1u;
    }
    motion_poke();
}

/* ---- shuffle ---- */

static Uint32 shuffled(void) { return held() >= 0 ? (Uint32)held() : SDL_GetTicks() - g_shuf; }

void sm_gather(const pick_t *deck, int n, int i) {
    int again = g_shuf != 0;
    g_nold = 0;
    g_wall = g_fwd = 0;
    if (still() && held() < 0) return;
    /* the order they lie in: the fan from behind, then those put away */
    for (int d = AHEAD; !again && d >= -PAST; --d) {
        int j = i + (d >= 0 ? d : -PAST - 1 - d);
        const slot_t *s = j >= 0 && j < n ? slot(j) : NULL;
        if (!s) continue;
        g_old[g_nold].p = deck[j];
        g_old[g_nold++].at = at(s);
    }
    g_shuf = (SDL_GetTicks() - (again ? GATHER_MS : 0) - 1) | 1u;
    memset(S, 0, sizeof(S));
    motion_poke();
}

int  sm_shuffling(void) { return !g_shuf ? 0 : shuffled() >= SHUF_MS + 400 ? 3 : shuffled() >= SHUF_MS ? 2 : 1; }
void sm_shuffle_end(void) { g_shuf = 0; g_nold = 0; }

typedef struct { float t, x, y, r; int slow; } key_t2;   /* slow: how it leaves this point */
static pose_t along(const key_t2 *k, int n, float t) {
    int i = 0;
    while (i < n - 2 && t >= k[i + 1].t) ++i;
    float u = (t - k[i].t) / (k[i + 1].t - k[i].t);
    u = k[i].slow ? bezier(u, 0.5f, 0, 0.7f, 0.6f) : bezier(u, 0.3f, 0.7f, 0.3f, 1);
    return (pose_t){k[i].x + (k[i + 1].x - k[i].x) * u, k[i].y + (k[i + 1].y - k[i].y) * u, k[i].r + (k[i + 1].r - k[i].r) * u, 0};
}

/* ---- a frame ---- */

static tilt_t card(const uint32_t *px, pose_t p, float scale, float sx) {
    if (ui_dots()) return (tilt_t){px, SD_W, SD_H, 18, (float)(MID_X - 6) + p.x, (float)(MID_Y - 6) + p.y, p.r, scale, sx, p.o};
    return (tilt_t){px, SC_W, SC_H, SC_RAD, SC_CX + p.x, SC_CY + p.y, p.r, scale, sx, p.o};
}

/* Something fixed on the card, its middle dx, dy from the card's. */
static tilt_t on_card(const tilt_t *c, const uint32_t *px, int w, int h, int rad, float dx, float dy, float deg) {
    float a = c->deg * 3.14159265f / 180, x = dx * c->scale * c->sx, y = dy * c->scale;
    return (tilt_t){px, w, h, rad, c->cx + x * cosf(a) - y * sinf(a), c->cy + x * sinf(a) + y * cosf(a), c->deg + deg, c->scale, c->sx, c->shade};
}

static int add(tilt_t *t, const uint32_t *back, const pick_t *p, pose_t at, float scale, float turn, float ph) {
    const scard_t *c = sc_find(p);
    float sx = fabsf(cosf(turn * 3.14159265f));
    int hidden = turn > 0.5f, n = 0;
    tilt_t k = card(hidden ? back : c ? c->face : sc_blank(), at, scale, sx);
    if (ui_dots()) {
        if (!hidden && c) { k.w = c->w; k.h = c->h; }
        t[0] = k;
        return 1;
    }
    if (c && c->photo && ph > 0.01f && !hidden) t[n++] = on_card(&k, c->photo, SC_PH_W, SC_PH_H, 10, -76 - 184 * ph, 83 + 20 * ph, -7 * ph);
    t[n++] = k;
    if (c && c->label && !hidden) t[n++] = on_card(&k, c->label, c->lw, SC_LB_H, 9, (float)c->lw / 2 - 16 - SC_W / 2, 131, -1.3f);
    return n;
}

static int shuffle(tilt_t *t, const uint32_t *back) {
    float ms = fminf((float)shuffled(), SHUF_MS);
    int n = 0;
    if (ms < GATHER_MS && g_nold) {
        float u = ms / GATHER_MS, m = 1 - bezier(u, 0.3f, 0.6f, 0.4f, 1);
        for (int i = 0; i < g_nold; ++i) {
            pose_t p = g_old[i].at;
            p = (pose_t){p.x * m, p.y * m, p.r * m, p.o * fmaxf(0, 1 - ms / 70)};
            n += add(t + n, back, &g_old[i].p, p, 1, u, 0);
        }
        return n;
    }
    if (ms < GATHER_MS) ms = GATHER_MS;
    for (int i = 0; i < 6; ++i) {   /* in two, one half into the other, and even again */
        float s = i % 2 ? 1 : -1, h = (float)(i >> 1), x = s * (232 + h * 8), go = 300 + (float)i * 34, r = s * (1.6f + h * 0.5f);
        if (ui_dots()) {   /* two smaller halves, in the middle of the tile */
            const float c = 84;
            x = c + s * (118 + h * 8);
            const key_t2 q[6] = {{GATHER_MS, 0, 0, 0, 0}, {290, x, 8 - h * 4, s * (5 + h), 0}, {go, x, 8 - h * 4, s * (5 + h), 1}, {go + 95, c + s * 7, -h * 2, r, 0}, {585, c + s * 7, -h * 2, r, 0}, {SHUF_MS, 0, 0, 0, 0}};
            t[n++] = card(back, along(q, 6, ms), 1, 1);
            continue;
        }
        const key_t2 k[6] = {{GATHER_MS, 0, 0, 0, 0}, {290, x, 8 - h * 4, s * (5 + h), 0}, {go, x, 8 - h * 4, s * (5 + h), 1}, {go + 95, s * 7, -h * 2, r, 0}, {585, s * 7, -h * 2, r, 0}, {SHUF_MS, 0, 0, 0, 0}};
        t[n++] = card(back, along(k, 6, ms), 1, 1);
    }
    return n;
}

void sm_forward(int on) { g_fwd = on ? stamp() : 0; motion_poke(); }
int  sm_forward_done(void) { return g_fwd && (still() || SDL_GetTicks() - g_fwd >= FWD_MS); }

int sm_moving(void) {
    if (g_wall && part(g_wall, 170) < 1) return 1;
    if (g_shuf || (g_fwd && !still())) return 1;
    for (int k = 0; k < SLOTS; ++k) if (S[k].used && (part(S[k].t0, S[k].dur) < 1 || (S[k].ph_t0 && (Sint32)(SDL_GetTicks() - S[k].ph_t0) < 240))) return 1;
    return 0;
}

SDL_Rect sm_art(const scard_t *c) {
    float s = g_top_scale;
    int w = (int)((float)(c->aw > c->ah ? c->aw : c->ah) * s + 0.5f);
    return (SDL_Rect){MID_X - w / 2, MID_Y + (ui_dots() ? 0 : (int)(SC_ART_DY * s)) - w / 2, w, w};
}

void sm_draw(app_ctx_t *ctx, SDL_Renderer *r, const pick_t *deck, int n, int i) {
    if (g_r != r) { g_tex = NULL; g_r = r; }
    if (!g_px) g_px = malloc((size_t)STAGE_W * (size_t)STAGE_H * 4);
    if (!g_tex && (g_tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, STAGE_W, STAGE_H)) != NULL) SDL_SetTextureBlendMode(g_tex, SDL_BLENDMODE_NONE);
    if (!g_px || !g_tex) return;
    const uint32_t *back = sc_back(r);
    tilt_t t[24];
    int m = 0;
    if (g_shuf) m = shuffle(t, back);
    else {
        /* the fan from behind, the top card, then those put away: a card on its way out or back flies over all */
        for (int d = AHEAD; d >= -PAST; --d) {
            int j = i + (d >= 0 ? d : -PAST - 1 - d);
            const slot_t *s = j >= 0 && j < n ? slot(j) : NULL;
            if (!s || (d == 0 && s->from.x < -300)) continue;
            pose_t p = at(s);
            float scale = 1, turn = s->turn > 0 ? 1 - bezier(part(s->t0, s->dur), 0.4f, 0.1f, 0.4f, 1) : 0;
            if (d == 0 && g_wall) { float w = sinf(part(g_wall, 170) * 3.14159265f); p.y += 14 * w; p.r += 1.2f * w; }
            if (d == 0 && g_fwd) { float w = still() ? 1 : bezier(part(g_fwd, FWD_MS), 0.2f, 0.8f, 0.3f, 1); p.r *= 1 - w; scale = 1 + 0.05f * w; }
            if (d == 0) g_top_scale = scale;
            m += add(t + m, back, &deck[j], p, scale, turn, photo(s));
        }
        const slot_t *s = slot(i);
        if (s && s->from.x < -300) m += add(t + m, back, &deck[i], at(s), 1, 0, photo(s));   /* taken back */
    }
    const SDL_Color g = ui_dots() ? app_theme(ctx)->surface : app_theme(ctx)->bg;
    tilt_draw(g_px, STAGE_W, STAGE_H, (uint32_t)g.r << 16 | (uint32_t)g.g << 8 | g.b, t, m);
    SDL_UpdateTexture(g_tex, NULL, g_px, STAGE_W * 4);
    SDL_RenderCopy(r, g_tex, NULL, &(SDL_Rect){ui_dots() ? 6 : 0, ui_dots() ? 6 : 0, STAGE_W, STAGE_H});
    if (sm_moving()) motion_poke();
}

void sm_free(void) {
    if (g_tex) SDL_DestroyTexture(g_tex);
    free(g_px);
    g_tex = NULL;
    g_px = NULL;
    sd_free();
    tilt_stop();
}
