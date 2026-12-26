/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/photos/photos_cache.h"
#include "core/dev_mode.h"
#include "core/fsx.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static uint64_t fnv(uint64_t h, const void *p, size_t n) {
    const unsigned char *s = p;
    for (size_t i = 0; i < n; ++i) h = (h ^ s[i]) * 1099511628211ull;
    return h;
}

static int cache_file(const char *path, int tw, int th, int mk, char *out, size_t cap) {
    if (dev_snapshot_active()) return -1;
    struct stat st;
    if (stat(path, &st) != 0) return -1;
    const char *root = getenv("POCKET_FILES_ROOT");
    char dir[512];
    snprintf(dir, sizeof(dir), "%s/.pocketos", (root && root[0]) ? root : "/mnt/SD1");
    if (mk && mkdir(dir, 0755) != 0 && errno != EEXIST) return -1;
    size_t dl = strlen(dir);
    snprintf(dir + dl, sizeof(dir) - dl, "/thumbs");
    if (mk && mkdir(dir, 0755) != 0 && errno != EEXIST) return -1;
    int64_t sz = (int64_t)st.st_size, mt = (int64_t)st.st_mtime;
    int32_t dims[2] = {tw, th};
    uint64_t h = fnv(1469598103934665603ull, path, strlen(path));
    h = fnv(h, &sz, sizeof(sz));
    h = fnv(h, &mt, sizeof(mt));
    h = fnv(h, dims, sizeof(dims));
    int n = snprintf(out, cap, "%s/%016llx.raw", dir, (unsigned long long)h);
    return (n > 0 && (size_t)n < cap) ? 0 : -1;
}

int phc_load(const char *path, int tw, int th, uint32_t **px) {
    *px = NULL;
    char fn[600];
    if (cache_file(path, tw, th, 0, fn, sizeof(fn))) return 0;
    FILE *f = fopen(fn, "rb");
    if (!f) return 0;
    unsigned char hd[8];
    int found = 0;
    if (fread(hd, 1, 8, f) == 8 && !memcmp(hd, "PTH1", 4)) {
        int w = hd[4] | hd[5] << 8, h = hd[6] | hd[7] << 8;
        if (w == 0 && h == 0) found = 1;
        else if (w == tw && h == th) {
            size_t n = (size_t)w * (size_t)h;
            uint32_t *b = malloc(n * 4);
            if (b && fread(b, 4, n, f) == n) { *px = b; found = 1; }
            else free(b);
        }
    }
    fclose(f);
    return found;
}

void phc_save(const char *path, int tw, int th, const uint32_t *px) {
    char fn[600];
    if (cache_file(path, tw, th, 1, fn, sizeof(fn))) return;
    int w = px ? tw : 0, h = px ? th : 0;
    unsigned char hd[8] = {'P', 'T', 'H', '1', (unsigned char)(w & 255), (unsigned char)(w >> 8),
                           (unsigned char)(h & 255), (unsigned char)(h >> 8)};
    size_t n = (size_t)w * (size_t)h;
    fsx_write(fn, hd, 8, px, n * 4, 0);
}
