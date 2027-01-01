/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* The cover-art job (worker thread, see media_artwork.h). Three sizes come
 * from one decode: 424 px (players), 208 px (albums wall, panels) and 48 px
 * (rows). Disk cache:
 * <prefs dir>/music-art/<key>-<size>.art = "PMA1", u16 w, u16 h, u64 sig,
 * then w*h RGB24 (w = h = 0: "no art"). sig covers the file's size + mtime
 * and its folder's mtime, so retagging or adding cover.jpg refreshes it. */
#include "domains/media/media_artwork.h"
#include "core/fsx.h"
#include "domains/media/media_session.h"
#include "music_client.h"
#include "music_tags.h"

#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "stb_image.h"

#define PIC_MAX    (8u * 1024 * 1024)      /* embedded picture / image file bytes */
#define IMG_MAX_PX (6L * 1024 * 1024)      /* refuse images above ~6 MP before decoding */
#define BIG_KEEP   48                      /* big (424 px, 540 KB) files kept on disk */
#define MID_KEEP   256                     /* mid (208 px, 130 KB) files kept: the albums wall */
#define ART_VER    1u

static uint64_t fnv(uint64_t h, const void *p, size_t n) {
    const unsigned char *s = p;
    for (size_t i = 0; i < n; ++i) h = (h ^ s[i]) * 1099511628211ull;
    return h;
}

static void cache_file(const char *dir, uint64_t key, int size, char *out, size_t cap) {
    snprintf(out, cap, "%s/%016llx-%d.art", dir, (unsigned long long)key, size);
}

static int cache_read(const char *dir, uint64_t key, int size, uint64_t sig, art_res_t *res) {
    char p[700];
    cache_file(dir, key, size, p, sizeof(p));
    FILE *f = fopen(p, "rb");
    if (!f) return 0;
    unsigned char h[16];
    int ok = 0;
    if (fread(h, 1, 16, f) == 16 && memcmp(h, "PMA1", 4) == 0) {
        int w = h[4] | (h[5] << 8), hh = h[6] | (h[7] << 8);
        uint64_t s = 0;
        for (int i = 0; i < 8; ++i) s |= (uint64_t)h[8 + i] << (8 * i);
        if (s == sig && w == 0 && hh == 0) { res->status = ART_NONE; ok = 1; }
        else if (s == sig && w == size && hh == size) {
            size_t n = (size_t)size * (size_t)size * 3;
            unsigned char *rgb = malloc(n);
            if (rgb && fread(rgb, 1, n, f) == n) { res->rgb = rgb; res->status = ART_READY; ok = 1; }
            else free(rgb);
        }
    }
    fclose(f);
    return ok;
}

static void prune(const char *dir, const char *suffix, int keep) {
    DIR *d = opendir(dir);
    if (!d) return;
    static char   names[640][40];   /* one worker thread */
    static time_t mt[640];
    int n = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL && n < 640) {
        size_t l = strlen(e->d_name);
        if (l >= sizeof(names[0]) || l < 8 || strcmp(e->d_name + l - 8, suffix) != 0) continue;
        char p[700];
        struct stat st;
        snprintf(p, sizeof(p), "%s/%s", dir, e->d_name);
        if (stat(p, &st) != 0) continue;
        memcpy(names[n], e->d_name, l + 1);
        mt[n++] = st.st_mtime;
    }
    closedir(d);
    while (n > keep) {   /* drop the oldest */
        int o = 0;
        for (int i = 1; i < n; ++i) if (mt[i] < mt[o]) o = i;
        char p[700];
        snprintf(p, sizeof(p), "%s/%s", dir, names[o]);
        remove(p);
        names[o][0] = '\0';
        mt[o] = mt[--n];
        memcpy(names[o], names[n], sizeof(names[0]));
    }
}

static void cache_write(const char *dir, uint64_t key, int size, uint64_t sig, const unsigned char *rgb) {
    char p[700], parent[640];
    snprintf(parent, sizeof(parent), "%s", dir);
    char *sl = strrchr(parent, '/');
    if (sl && sl != parent) { *sl = '\0'; mkdir(parent, 0755); }
    if (mkdir(dir, 0755) != 0 && errno != EEXIST) return;
    cache_file(dir, key, size, p, sizeof(p));
    int w = rgb ? size : 0;
    unsigned char h[16] = {'P', 'M', 'A', '1', (unsigned char)w, (unsigned char)(w >> 8), (unsigned char)w, (unsigned char)(w >> 8)};
    for (int i = 0; i < 8; ++i) h[8 + i] = (unsigned char)(sig >> (8 * i));
    size_t n = rgb ? (size_t)size * (size_t)size * 3 : 0;
    fsx_write(p, h, 16, rgb, n, 0);
}

/* Centre-crop src (w x h RGB) to a square and box-average it to ds x ds. */
static void scale_square(const unsigned char *src, int w, int h, unsigned char *dst, int ds) {
    int s = w < h ? w : h, ox = (w - s) / 2, oy = (h - s) / 2;
    for (int dy = 0; dy < ds; ++dy) {
        int y0 = oy + (int)((long)dy * s / ds), y1 = oy + (int)((long)(dy + 1) * s / ds);
        if (y1 <= y0) y1 = y0 + 1;
        for (int dx = 0; dx < ds; ++dx) {
            int x0 = ox + (int)((long)dx * s / ds), x1 = ox + (int)((long)(dx + 1) * s / ds);
            if (x1 <= x0) x1 = x0 + 1;
            unsigned long acc[3] = {0, 0, 0}, n = 0;
            for (int y = y0; y < y1 && y < h; ++y) {
                const unsigned char *p = src + ((size_t)y * (size_t)w + (size_t)x0) * 3;
                for (int x = x0; x < x1 && x < w; ++x, p += 3) { acc[0] += p[0]; acc[1] += p[1]; acc[2] += p[2]; ++n; }
            }
            unsigned char *o = dst + ((size_t)dy * (size_t)ds + (size_t)dx) * 3;
            for (int c = 0; c < 3; ++c) o[c] = (unsigned char)(n ? acc[c] / n : 0);
        }
    }
}

static int decode(const unsigned char *data, size_t n, unsigned char *big) {
    int w = 0, h = 0, comp = 0;
    if (n == 0 || n > INT_MAX || !stbi_info_from_memory(data, (int)n, &w, &h, &comp)) return 0;
    if (w < 1 || h < 1 || w > 4096 || h > 4096 || (long)w * h > IMG_MAX_PX) return 0;
    unsigned char *img = stbi_load_from_memory(data, (int)n, &w, &h, &comp, 3);
    if (!img) return 0;
    scale_square(img, w, h, big, MEDIA_ART_BIG);
    stbi_image_free(img);
    return 1;
}

static unsigned char *read_file(const char *p, size_t max, size_t *n) {
    struct stat st;
    if (stat(p, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || (size_t)st.st_size > max) return NULL;
    FILE *f = fopen(p, "rb");
    unsigned char *b = f ? malloc((size_t)st.st_size) : NULL;
    if (b && fread(b, 1, (size_t)st.st_size, f) == (size_t)st.st_size) *n = (size_t)st.st_size;
    else { free(b); b = NULL; }
    if (f) fclose(f);
    return b;
}

/* cover.* > folder.* > front.* > album.* (jpg / jpeg / png, any case). */
static int folder_image(const char *dir, char *out, size_t cap) {
    static const char *const stems[] = {"cover", "folder", "front", "album"};
    DIR *d = opendir(dir);
    if (!d) return 0;
    int best = 99;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        const char *dot = strrchr(e->d_name, '.');
        if (!dot || (strcasecmp(dot, ".jpg") && strcasecmp(dot, ".jpeg") && strcasecmp(dot, ".png"))) continue;
        size_t sl = (size_t)(dot - e->d_name);
        for (int i = 0; i < 4 && i < best; ++i)
            if (sl == strlen(stems[i]) && strncasecmp(e->d_name, stems[i], sl) == 0) {
                if ((size_t)snprintf(out, cap, "%s/%s", dir, e->d_name) < cap) best = i;
                break;
            }
    }
    closedir(d);
    return best < 99;
}

void art_job(const art_req_t *q, art_res_t *res, const char *cache_dir) {
    static int writes;
    res->key = q->key; res->size = q->size; res->status = ART_RETRY; res->rgb = NULL;
    char path[1024], dir[1024];
    if (music_client_path(q->gen, q->kind, q->idx, path, sizeof(path)) != 0) return;   /* list changed: retry */
    struct stat st, ds;
    if (stat(path, &st) != 0) { res->status = ART_NONE; return; }
    snprintf(dir, sizeof(dir), "%s", path);
    char *sl = strrchr(dir, '/');
    if (sl) *sl = '\0'; else snprintf(dir, sizeof(dir), ".");
    int64_t sig_in[4] = {(int64_t)st.st_size, (int64_t)st.st_mtime, stat(dir, &ds) == 0 ? (int64_t)ds.st_mtime : 0, ART_VER};
    uint64_t sig = fnv(1469598103934665603ull, sig_in, sizeof(sig_in));
    if (cache_dir[0] && cache_read(cache_dir, q->key, q->size, sig, res)) return;

    unsigned char *big = malloc((size_t)MEDIA_ART_BIG * MEDIA_ART_BIG * 3);
    if (!big) return;
    size_t n = 0;
    unsigned char *data = mtag_picture(path, PIC_MAX, &n);
    int ok = data && decode(data, n, big);   /* too large / not PNG or JPEG: try the folder image */
    free(data);
    char img[1100];
    if (!ok && folder_image(dir, img, sizeof(img)) && (data = read_file(img, PIC_MAX, &n)) != NULL) {
        ok = decode(data, n, big);
        free(data);
    }
    unsigned char thumb[MEDIA_ART_THUMB * MEDIA_ART_THUMB * 3];
    unsigned char *mid = ok ? malloc((size_t)MEDIA_ART_MID * MEDIA_ART_MID * 3) : NULL;
    if (ok) scale_square(big, MEDIA_ART_BIG, MEDIA_ART_BIG, thumb, MEDIA_ART_THUMB);
    if (mid) scale_square(big, MEDIA_ART_BIG, MEDIA_ART_BIG, mid, MEDIA_ART_MID);
    if (cache_dir[0]) {
        cache_write(cache_dir, q->key, MEDIA_ART_BIG, sig, ok ? big : NULL);
        if (mid || !ok) cache_write(cache_dir, q->key, MEDIA_ART_MID, sig, mid);
        cache_write(cache_dir, q->key, MEDIA_ART_THUMB, sig, ok ? thumb : NULL);
        if (ok && ++writes % 16 == 1) { prune(cache_dir, "-424.art", BIG_KEEP); prune(cache_dir, "-320.art", 0); prune(cache_dir, "-208.art", MID_KEEP); }
    }
    if (!ok) { free(big); res->status = ART_NONE; return; }
    if (q->size == MEDIA_ART_MID) {
        free(big);
        if (!mid) return;
        res->rgb = mid; res->status = ART_READY;
        return;
    }
    free(mid);
    if (q->size == MEDIA_ART_THUMB) {
        free(big);
        big = malloc(sizeof(thumb));
        if (!big) return;
        memcpy(big, thumb, sizeof(thumb));
    }
    res->rgb = big;
    res->status = ART_READY;
}
