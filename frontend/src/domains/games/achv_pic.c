/* SPDX-License-Identifier: AGPL-3.0-only */
/* Pictures of achievements as textures (achv_pic.h). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/achv_pic.h"
#include "domains/games/achv_data.h"
#include "domains/games/achv_req.h"
#include "domains/games/games_icons.h"
#include "core/draw.h"
#include "core/fsx.h"
#include "core/motion.h"
#include "stb_image.h"

#include "core/achv_account.h"
#include "core/achv_net.h"
#include "core/dev_mode.h"
#include "core/recents.h"
#include "core/sys_hw.h"
#include "rc_api_runtime.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define KEEP 20
#define PER_FRAME 2
#define MAX_SIDE 512

static struct { char badge[12]; int grey; unsigned used; SDL_Texture *t; } g_p[KEEP];   /* t NULL = no such file */
static unsigned g_clock, g_rev;
static int      g_left = PER_FRAME;

void achv_pic_begin(void) { g_left = PER_FRAME; }

/* ---- missing ones ---- */

#define MAX_WANT 200
static char **g_want;   /* url, path pairs */
static int    g_wants;

static int may_ask(void) {
    if (!achv_acc().user[0] || recents_paused()) return 0;
    return dev_snapshot_active() ? achv_host() != NULL : sys_hw_wifi_state() == 1;
}

void achv_pic_want(const char *badge) {
    char p[720];
    if (!badge[0] || g_wants >= MAX_WANT || !may_ask() || access(achv_pic_path(badge, p, sizeof(p)), F_OK) == 0) return;
    if (!g_want && !(g_want = calloc(MAX_WANT * 2, sizeof(*g_want)))) return;
    rc_api_fetch_image_request_t q = {badge, RC_IMAGE_TYPE_ACHIEVEMENT};
    rc_api_host_t host = {achv_host(), achv_host()};
    rc_api_request_t r;
    if (rc_api_init_fetch_image_request_hosted(&r, &q, host.host ? &host : NULL) == RC_OK) {
        char *url = strdup(r.url), *path = strdup(p);
        if (url && path) { g_want[g_wants * 2] = url; g_want[g_wants * 2 + 1] = path; ++g_wants; }
        else { free(url); free(path); }
    }
    rc_api_destroy_request(&r);
}

void achv_pic_get(void) {
    if (g_wants) achv_req_pictures(g_want, g_wants);   /* taken over */
    else free(g_want);
    g_want = NULL;
    g_wants = 0;
}

static SDL_Texture *load(SDL_Renderer *r, const char *badge, int grey) {
    char p[720];
    int w, h, c;
    achv_pic_path(badge, p, sizeof(p));
    unsigned char *b = stbi_info(p, &w, &h, &c) && w <= MAX_SIDE && h <= MAX_SIDE ? stbi_load(p, &w, &h, &c, 4) : NULL;
    if (!b) return NULL;
    for (int i = 0; grey && i < w * h; ++i) {
        unsigned char *q = b + i * 4;
        q[0] = q[1] = q[2] = (unsigned char)((q[0] * 77 + q[1] * 150 + q[2] * 29) >> 9);   /* grey, and half as bright */
    }
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (t) {
        SDL_UpdateTexture(t, NULL, b, w * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
    }
    stbi_image_free(b);
    return t;
}

void achv_pic_free(void) {
    for (int i = 0; i < KEEP; ++i) if (g_p[i].t) SDL_DestroyTexture(g_p[i].t);
    memset(g_p, 0, sizeof(g_p));
}

static SDL_Texture *get(SDL_Renderer *r, const char *badge, int grey) {
    int at = 0;
    if (!badge[0]) return NULL;
    if (g_rev != achv_req_pictures_rev()) {   /* some came: look again for the missing ones */
        g_rev = achv_req_pictures_rev();
        for (int i = 0; i < KEEP; ++i) if (!g_p[i].t) g_p[i].badge[0] = '\0';
    }
    for (int i = 0; i < KEEP; ++i) {
        if (g_p[i].grey == grey && !strcmp(g_p[i].badge, badge)) { g_p[i].used = ++g_clock; return g_p[i].t; }
        if (g_p[i].used < g_p[at].used) at = i;
    }
    if (g_left <= 0) { motion_poke(); return NULL; }
    --g_left;
    if (g_p[at].t) SDL_DestroyTexture(g_p[at].t);
    str_copy(g_p[at].badge, sizeof(g_p[at].badge), badge);
    g_p[at].grey = grey; g_p[at].used = ++g_clock;
    return g_p[at].t = load(r, badge, grey);
}

void achv_cup(SDL_Renderer *r, int px, int cx, int cy, SDL_Color c) { games_icon_draw(r, GICON_CUP, px, cx - px / 2, cy - px / 2, c); }

void achv_pic_draw(SDL_Renderer *r, const char *badge, int grey, int x, int y, int s, SDL_Color tile, SDL_Color ink) {
    SDL_Texture *t = get(r, badge, grey);
    if (t) { SDL_RenderCopy(r, t, NULL, &(SDL_Rect){x, y, s, s}); return; }
    draw_rrect(r, x, y, s, s, s / 5, tile);
    achv_cup(r, s / 2, x + s / 2, y + s / 2, ink);
}
