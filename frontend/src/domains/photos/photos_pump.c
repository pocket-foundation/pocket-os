/* SPDX-License-Identifier: AGPL-3.0-only */
/* Main-thread side of the Photos decoder: takes finished jobs (thumb ->
 * texture LRU, view -> viewer slot) and, when the worker is idle, submits the
 * most useful next job: the viewer's picture, then its one preload, then the
 * missing thumbs of the visible wall cells only (no background indexing); a
 * folder in view is read once for its tile (first picture, counts).
 * A thumb is made at the cell size of the interface in use, flattened onto
 * the viewer's canvas colour and given its rounded corners here, once, so the
 * wall copies it 1:1 and only the corner bands blend (ph_thumb_draw). */
#include "domains/photos/photos_priv.h"
#include "domains/photos/photos_worker.h"
#include "core/remote_pics.h"

#include <stdlib.h>
#include <string.h>

typedef struct { uint64_t key; SDL_Texture *tex; unsigned stamp; } lru_t;
static lru_t    g_lru[PH_LRU];
static unsigned g_clock;
static SDL_Renderer *g_r;

static uint64_t key_of(int idx) {
    char p[PH_MAX_P];
    if (ph_entry_path(idx, p, sizeof(p)) != 0) return 0;
    uint64_t h = 1469598103934665603ull;
    for (const unsigned char *s = (const unsigned char *)p; *s; ++s) h = (h ^ *s) * 1099511628211ull;
    h = (h ^ (uint64_t)ph_geo().cw) * 1099511628211ull;   /* the other interface has its own size */
    return h ? h : 1;
}

static lru_t *find(uint64_t key) {
    for (int i = 0; i < PH_LRU; ++i) if (g_lru[i].tex && g_lru[i].key == key) return &g_lru[i];
    return NULL;
}

SDL_Texture *ph_thumb_get(int idx) {
    uint64_t k = key_of(idx);
    lru_t *e = k ? find(k) : NULL;
    if (!e) return NULL;
    e->stamp = ++g_clock;
    return e->tex;
}

#define CANVAS 0x0E0F11u

/* Transparent pixels onto the canvas colour, then the cell's rounded corners into the alpha. */
static void finish_thumb(uint32_t *px, int w, int h, int rad) {
    for (int i = 0; i < w * h; ++i) {
        uint32_t p = px[i], a = p >> 24;
        if (a == 255) continue;
        uint32_t rb = ((p & 0xFF00FFu) * a + (CANVAS & 0xFF00FFu) * (255 - a)) / 255, g = ((p & 0xFF00u) * a + (CANVAS & 0xFF00u) * (255 - a)) / 255;
        px[i] = 0xFF000000u | (rb & 0xFF00FFu) | (g & 0xFF00u);
    }
    if (rad * 2 > w || rad * 2 > h) return;
    for (int y = 0; y < rad; ++y)
        for (int x = 0; x < rad; ++x) {
            double dx = rad - x - 0.5, dy = rad - y - 0.5, cov = rad + 0.5 - SDL_sqrt(dx * dx + dy * dy);
            if (cov >= 1.0) continue;
            uint32_t a = cov <= 0.0 ? 0u : (uint32_t)(cov * 255.0);
            int xs[2] = {x, w - 1 - x}, ys[2] = {y, h - 1 - y};
            for (int k = 0; k < 4; ++k) {
                uint32_t *q = &px[(size_t)ys[k >> 1] * (size_t)w + (size_t)xs[k & 1]];
                *q = (*q & 0x00FFFFFFu) | (a << 24);
            }
        }
}

/* The top `h` px of a thumb at (x, y), 1:1. Only the rounded corner bands blend. */
void ph_thumb_draw(SDL_Renderer *r, SDL_Texture *t, int x, int y, int h) {
    int tw, th, rad = ph_geo().rad;
    SDL_QueryTexture(t, NULL, NULL, &tw, &th);
    if (h > th) h = th;
    int foot = h == th ? rad : 0;   /* a cut thumb (album tile) has a straight lower edge */
    SDL_Rect s = {0, 0, tw, rad}, d = {x, y, tw, rad};
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    SDL_RenderCopy(r, t, &s, &d);
    if (foot) { s.y = th - rad; d.y = y + h - rad; SDL_RenderCopy(r, t, &s, &d); }
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
    s.y = rad; s.h = h - rad - foot; d.y = y + rad; d.h = s.h;
    SDL_RenderCopy(r, t, &s, &d);
}

static void put_thumb(uint64_t key, const phd_result_t *res) {
    if (!g_r || !res->px) return;
    finish_thumb(res->px, res->w, res->h, ph_geo().rad);
    lru_t *slot = &g_lru[0];
    for (int i = 0; i < ph_lru(); ++i) {
        if (!g_lru[i].tex) { slot = &g_lru[i]; break; }
        if (g_lru[i].stamp < slot->stamp) slot = &g_lru[i];
    }
    if (slot->tex) SDL_DestroyTexture(slot->tex);
    slot->tex = SDL_CreateTexture(g_r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, res->w, res->h);
    if (!slot->tex) return;
    SDL_UpdateTexture(slot->tex, NULL, res->px, res->w * 4);
    slot->key = key;
    slot->stamp = ++g_clock;
}

static void deliver(phw_job_t *j) {
    int fresh = (j->gen == ph_gen && j->idx >= 0 && j->idx < ph_count);
    if (j->kind == PHW_THUMB || j->kind == PHW_ALBUM) {
        if (fresh && j->tw != ph_geo().cw) fresh = 0;   /* the interface changed meanwhile: ask again */
        if (fresh && j->kind == PHW_ALBUM) {
            ph_entry_t *e = &ph_entries[j->idx];
            e->probed = 1; e->n_photos = j->n_photos; e->n_dirs = j->n_dirs;
        }
        if (fresh && j->res.err == PHD_OK) put_thumb(key_of(j->idx), &j->res);
        else if (fresh) ph_entries[j->idx].bad = 1;
        free(j->res.px);
        return;
    }
    ph_pic_t *dst = (j->slot == 0) ? &phv_cur : &phv_next;
    if (!fresh || !phv_open) { free(j->res.px); return; }
    phv_pic_free(dst);
    dst->px = j->res.px; dst->w = j->res.w; dst->h = j->res.h;
    dst->ow = j->res.ow; dst->oh = j->res.oh; dst->err = j->res.err;
    dst->idx = j->idx; dst->gen = j->gen;
    memcpy(dst->taken, j->res.taken, sizeof(dst->taken));
    if (j->slot == 0) phv_mark_dirty();
}

static int submit(int kind, int idx, int slot) {
    phw_job_t j;
    memset(&j, 0, sizeof(j));
    j.kind = kind; j.idx = idx; j.gen = ph_gen; j.slot = slot;
    j.tw = ph_geo().cw; j.th = ph_geo().ch;
    if (ph_entry_path(idx, j.path, sizeof(j.path)) != 0) return -1;
    return phw_submit(&j);
}

static int pic_is(const ph_pic_t *p, int idx) { return p->idx == idx && p->gen == ph_gen; }

void ph_pump(SDL_Renderer *r) {
    g_r = r;
    phw_job_t j;
    if (ph_remote) rp_pump(phv_open ? phv_idx : -1, phv_dir);   /* network folder: collect / start fetches */
    if (phw_take(&j)) deliver(&j);
    if (!phw_idle()) return;
    if (phv_open) {
        if (phv_idx >= 0 && !pic_is(&phv_cur, phv_idx)) {
            if (pic_is(&phv_next, phv_idx)) {   /* the preload is the one: swap it in */
                ph_pic_t t = phv_cur; phv_cur = phv_next; phv_next = t;
                phv_mark_dirty();
            } else if (ph_remote && rp_state(phv_idx) == RP_FAIL) {   /* the fetch failed: the error state */
                phv_pic_free(&phv_cur);
                phv_cur.idx = phv_idx; phv_cur.gen = ph_gen; phv_cur.err = PH_ERR_FETCH;
                phv_mark_dirty();
            } else if (ph_remote && rp_state(phv_idx) != RP_READY) return;   /* still arriving: "loading" */
            else { submit(PHW_VIEW, phv_idx, 0); return; }
        }
        int n = ph_next_photo(phv_idx, phv_dir);
        if (n >= 0 && !pic_is(&phv_next, n) && (!ph_remote || rp_state(n) == RP_READY)) submit(PHW_VIEW, n, 1);
        return;
    }
    if (ph_remote) return;   /* a server folder has no wall */
    int first = ph_top_row * ph_cols();
    for (int i = first; i < ph_count && i < first + ph_cols() * (ph_rows() + 1); ++i) {   /* + the peeking row */
        if (ph_entries[i].bad) continue;
        uint64_t k = key_of(i);
        if (k && !find(k)) { submit(ph_entries[i].is_dir ? PHW_ALBUM : PHW_THUMB, i, 0); return; }
    }
}

int ph_busy(void) { return !phw_idle(); }

void ph_pump_shutdown(void) {
    phw_shutdown();
    for (int i = 0; i < PH_LRU; ++i) {
        if (g_lru[i].tex) SDL_DestroyTexture(g_lru[i].tex);
        g_lru[i].tex = NULL;
    }
}
