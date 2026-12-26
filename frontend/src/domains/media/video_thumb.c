/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Video thumbnails for recent activity (home's continue card).
 *
 * 1. A poster next to the file wins: <stem>.jpg / .png, <stem>-poster.*,
 *    <stem>-thumb.*, else poster / folder / cover .jpg / .png in its folder.
 * 2. Else the frame where you stopped watching: while a video plays, the
 *    frame mpv just drew is sampled down to 320 px at most every 4 s (black
 *    bars cropped, all-black frames skipped); save_position() writes the last
 *    one to <prefs dir>/video-thumbs/<hash>.vth = "PVT1", u16 w, u16 h, then
 *    w*h ARGB. No extra decoding, nothing while paused or idle. At most
 *    THUMB_KEEP files are kept (oldest go first). */
#include "domains/media/video_player_priv.h"
#include <SDL.h>
#include "core/dev_mode.h"
#include "core/prefs.h"
#include "core/recents.h"
#include "core/fsx.h"

#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "stb_image.h"

#define VT_MAX     320
#define GRAB_MS    4000u
#define THUMB_KEEP 64
#define FILE_MAX   (8L * 1024 * 1024)

static uint32_t g_px[VT_MAX * VT_MAX];
static int      g_w, g_h;
static Uint32   g_last;
static unsigned g_saved;   /* bumps on every save: the texture cache looks again */

static int lit(const uint8_t *p) { return p[0] > 24 || p[1] > 24 || p[2] > 24; }   /* bgra */

static int row_lit(const uint8_t *b, int pitch, int y, int x0, int x1) {
    int step = (x1 - x0) / 32 + 1;
    for (int x = x0; x <= x1; x += step) if (lit(b + (size_t)y * pitch + (size_t)x * 4)) return 1;
    return 0;
}

static int col_lit(const uint8_t *b, int pitch, int x, int y0, int y1) {
    int step = (y1 - y0) / 32 + 1;
    for (int y = y0; y <= y1; y += step) if (lit(b + (size_t)y * pitch + (size_t)x * 4)) return 1;
    return 0;
}

void vt_reset(void) { g_w = g_h = 0; g_last = 0; }

void vt_grab(const void *bgra, int w, int h, int pitch) {
    Uint32 now = SDL_GetTicks();
    if (!bgra || w < 16 || h < 16 || (g_last && now - g_last < GRAB_MS)) return;
    g_last = now;
    const uint8_t *b = bgra;
    int top = 0, bot = h - 1, l = 0, rt = w - 1;
    while (top < bot && !row_lit(b, pitch, top, 0, w - 1)) ++top;
    while (bot > top && !row_lit(b, pitch, bot, 0, w - 1)) --bot;
    while (l < rt && !col_lit(b, pitch, l, top, bot)) ++l;
    while (rt > l && !col_lit(b, pitch, rt, top, bot)) --rt;
    int cw = rt - l + 1, ch = bot - top + 1;
    if (cw < 16 || ch < 16) { g_last = now - GRAB_MS + 500; return; }   /* black: try again soon */
    int tw = VT_MAX, th = ch * VT_MAX / cw;
    if (th > VT_MAX) { th = VT_MAX; tw = cw * VT_MAX / ch; }
    if (tw < 1) tw = 1;
    if (th < 1) th = 1;
    for (int y = 0; y < th; ++y) {
        const uint8_t *row = b + (size_t)(top + (long)y * ch / th) * pitch;
        for (int x = 0; x < tw; ++x) {
            const uint8_t *p = row + (size_t)(l + (long)x * cw / tw) * 4;
            g_px[y * tw + x] = 0xFF000000u | ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0];
        }
    }
    g_w = tw;
    g_h = th;
}

static int thumb_dir(char *out, size_t cap) {
    char dir[600];
    prefs_dir(dir, sizeof(dir));
    if (!dir[0] || dev_snapshot_active()) return 0;
    snprintf(out, cap, "%.600s/video-thumbs", dir);
    return 1;
}

static void thumb_file(const char *dir, const char *path, char *out, size_t cap) {
    uint64_t h = 1469598103934665603ull;
    for (const char *s = path; *s; ++s) h = (h ^ (unsigned char)*s) * 1099511628211ull;
    snprintf(out, cap, "%s/%016llx.vth", dir, (unsigned long long)h);
}

static void prune(const char *dir) {
    DIR *d = opendir(dir);
    if (!d) return;
    int n = 0;
    char old[900] = "";
    time_t oldest = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (!strstr(de->d_name, ".vth")) continue;
        char p[900];
        struct stat st;
        snprintf(p, sizeof(p), "%s/%.200s", dir, de->d_name);
        if (stat(p, &st) != 0) continue;
        ++n;
        if (!old[0] || st.st_mtime < oldest) { oldest = st.st_mtime; snprintf(old, sizeof(old), "%s", p); }
    }
    closedir(d);
    if (n > THUMB_KEEP && old[0]) remove(old);
}

void vt_save(const char *path) {
    char dir[640], f[700];
    if (!path || !path[0] || !g_w || !thumb_dir(dir, sizeof(dir))) return;
    mkdir(dir, 0755);
    thumb_file(dir, path, f, sizeof(f));
    unsigned char hd[8] = {'P', 'V', 'T', '1', (unsigned char)(g_w & 255), (unsigned char)(g_w >> 8),
                           (unsigned char)(g_h & 255), (unsigned char)(g_h >> 8)};
    if (fsx_write(f, hd, 8, g_px, 4 * (size_t)g_w * g_h, 0) == 0) { ++g_saved; prune(dir); }
}

time_t vp_last_here(const char *path) {
    char dir[640], f[700];
    struct stat st;
    time_t t = 0;
    int n = 0;
    if (thumb_dir(dir, sizeof(dir))) {   /* saved with the place, also of a video that recent activity leaves out */
        thumb_file(dir, path, f, sizeof(f));
        if (stat(f, &st) == 0) t = st.st_mtime;
    }
    const recent_item_t *it = recents_list(&n);
    for (int i = 0; i < n; ++i) if (it[i].cat == REC_VIDEO && it[i].ts > t && strcmp(it[i].path, path) == 0) t = it[i].ts;
    return t;
}

/* ---- texture for home (one slot: home shows one video) ---- */

static SDL_Texture *make_tex(SDL_Renderer *r, const uint32_t *px, int w, int h) {
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (t) SDL_UpdateTexture(t, NULL, px, w * 4);
    return t;
}

/* Box-filter an RGBA image down to fit VT_MAX: malloc'd ARGB, NULL = no picture. */
static uint32_t *from_image(const char *file, int *ow, int *oh) {
    struct stat st;
    int w = 0, h = 0, comp = 0;
    if (stat(file, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || st.st_size > FILE_MAX) return NULL;
    if (!stbi_info(file, &w, &h, &comp) || w < 1 || h < 1 || w > 4096 || h > 4096) return NULL;
    unsigned char *img = stbi_load(file, &w, &h, &comp, 4);
    if (!img) return NULL;
    int tw = w, th = h;
    if (tw > VT_MAX || th > VT_MAX) {
        if (w >= h) { tw = VT_MAX; th = h * VT_MAX / w; } else { th = VT_MAX; tw = w * VT_MAX / h; }
    }
    if (tw < 1) tw = 1;
    if (th < 1) th = 1;
    uint32_t *px = malloc((size_t)tw * th * 4);
    if (px) {
        for (int y = 0; y < th; ++y) {
            int y0 = (int)((long)y * h / th), y1 = (int)((long)(y + 1) * h / th);
            if (y1 <= y0) y1 = y0 + 1;
            for (int x = 0; x < tw; ++x) {
                int x0 = (int)((long)x * w / tw), x1 = (int)((long)(x + 1) * w / tw);
                if (x1 <= x0) x1 = x0 + 1;
                unsigned long s[3] = {0, 0, 0}, n = 0;
                for (int yy = y0; yy < y1; ++yy)
                    for (int xx = x0; xx < x1; ++xx) {
                        const unsigned char *p = img + ((size_t)yy * w + xx) * 4;
                        s[0] += p[0]; s[1] += p[1]; s[2] += p[2]; ++n;
                    }
                px[y * tw + x] = 0xFF000000u | (uint32_t)(s[0] / n) << 16 | (uint32_t)(s[1] / n) << 8 | (uint32_t)(s[2] / n);
            }
        }
        *ow = tw; *oh = th;
    }
    stbi_image_free(img);
    return px;
}

static uint32_t *find_poster(const char *path, int *w, int *h) {
    char stem[512], dir[512], f[600];
    snprintf(stem, sizeof(stem), "%s", path);
    char *dot = strrchr(stem, '.'), *sl = strrchr(stem, '/');
    if (dot && (!sl || dot > sl)) *dot = '\0';
    snprintf(dir, sizeof(dir), "%s", path);
    sl = strrchr(dir, '/');
    if (sl) *sl = '\0';
    static const char *const own[] = {"", "-poster", "-thumb"};
    static const char *const ext[] = {"jpg", "png", "jpeg"};
    for (int i = 0; i < 3; ++i)
        for (int e = 0; e < 3; ++e) {
            snprintf(f, sizeof(f), "%.500s%s.%s", stem, own[i], ext[e]);
            uint32_t *px = from_image(f, w, h);
            if (px) return px;
        }
    static const char *const shared[] = {"poster", "folder", "cover"};
    for (int i = 0; i < 3; ++i)
        for (int e = 0; e < 2; ++e) {
            snprintf(f, sizeof(f), "%.500s/%s.%s", dir, shared[i], ext[e]);
            uint32_t *px = from_image(f, w, h);
            if (px) return px;
        }
    return NULL;
}

static uint32_t *from_grab(const char *path, int *ow, int *oh) {
    char dir[640], f[700];
    if (!thumb_dir(dir, sizeof(dir))) return NULL;
    thumb_file(dir, path, f, sizeof(f));
    FILE *fp = fopen(f, "rb");
    if (!fp) return NULL;
    unsigned char hd[8];
    uint32_t *px = NULL;
    if (fread(hd, 1, 8, fp) == 8 && memcmp(hd, "PVT1", 4) == 0) {
        int w = hd[4] | hd[5] << 8, h = hd[6] | hd[7] << 8;
        px = (w > 0 && h > 0 && w <= VT_MAX && h <= VT_MAX) ? malloc((size_t)w * h * 4) : NULL;
        if (px && fread(px, 4, (size_t)w * h, fp) != (size_t)w * h) { free(px); px = NULL; }
        *ow = w; *oh = h;
    }
    fclose(fp);
    return px;
}

/* The picture of a video as malloc'd ARGB (poster, else the saved frame);
 * NULL = none. Touches no shared state: the library's thumbnail worker calls
 * it off the render thread (media_vthumb.c). */
uint32_t *vt_pixels(const char *path, int *w, int *h) {
    uint32_t *px = find_poster(path, w, h);
    return px ? px : from_grab(path, w, h);
}

unsigned vt_saved_gen(void) { return g_saved; }

static char          g_key[256];
static SDL_Texture  *g_tex;
static SDL_Renderer *g_owner;
static unsigned      g_gen = ~0u;

void vt_shutdown(void) {
    if (g_tex) SDL_DestroyTexture(g_tex);
    g_tex = NULL;
    g_owner = NULL;
    g_key[0] = '\0';
}

SDL_Texture *video_thumb_tex(SDL_Renderer *r, const char *path) {
    if (!path || !path[0]) return NULL;
    if (g_owner == r && g_gen == g_saved && strcmp(g_key, path) == 0) return g_tex;
    vt_shutdown();
    g_owner = r;
    g_gen = g_saved;
    snprintf(g_key, sizeof(g_key), "%s", path);
    int w = 0, h = 0;
    uint32_t *px = vt_pixels(path, &w, &h);
    if (px) g_tex = make_tex(r, px, w, h);
    free(px);
    return g_tex;
}
