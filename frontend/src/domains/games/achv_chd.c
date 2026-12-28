/* SPDX-License-Identifier: AGPL-3.0-only */
/* One track of a packed disc (.chd), read sector by sector for the fingerprint of a game (achv_chd.h). */
#include "domains/games/achv_chd.h"
#include "libchdr/chd.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { chd_file *f; uint8_t *hunk; uint32_t have, per, unit, count; uint32_t lba, at, len; int skip; } disc_t;   /* lba: the track's first sector on the disc, at: in the file */

/* One sector as it is stored, NULL past the end or on a damaged file. */
static const uint8_t *unit_at(disc_t *d, uint32_t s) {
    if (s >= d->count) return NULL;
    if (s / d->per != d->have) {
        d->have = UINT32_MAX;
        if (chd_read(d->f, s / d->per, d->hunk) != CHDERR_NONE) return NULL;
        d->have = s / d->per;
    }
    return d->hunk + (size_t)(s % d->per) * d->unit;
}

void achv_chd_close(void *p) {
    disc_t *d = p;
    if (d->f) chd_close(d->f);
    free(d->hunk);
    free(d);
}

int achv_chd_is(const char *path) {
    char m[8] = {0};
    FILE *f = fopen(path, "rb");
    if (f) { if (fread(m, 1, 8, f) != 8) m[0] = '\0'; fclose(f); }
    return memcmp(m, "MComprHD", 8) == 0;
}

/* The tracks as the disc lists them; each starts on a multiple of four sectors in the file. 0 = it has no such track. */
static int find_track(disc_t *d, uint32_t want, char *type) {
    char m[256], ty[16];
    uint32_t lba = 0, at = 0, best = 0;
    int found = 0;
    for (uint32_t i = 0; i < 99; ++i) {
        static const uint32_t TAG[] = {CDROM_TRACK_METADATA2_TAG, CDROM_TRACK_METADATA_TAG, GDROM_TRACK_METADATA_TAG, GDROM_OLD_METADATA_TAG};
        int no = 0, frames = 0, pad = 0, ok = 0;
        memset(m, 0, sizeof(m));
        for (int k = 0; k < 4 && !ok; ++k) ok = chd_get_metadata(d->f, TAG[k], i, m, sizeof(m) - 1, NULL, NULL, NULL) == CHDERR_NONE;
        if (!ok || sscanf(m, "TRACK:%d TYPE:%15s SUBTYPE:%*s FRAMES:%d PAD:%d", &no, ty, &frames, &pad) < 3 || frames <= 0 || frames > 1 << 20) break;
        int data = strcmp(ty, "AUDIO") != 0;
        uint32_t len = (uint32_t)(pad > 0 && pad < frames ? frames - pad : frames);
        if (want == ACHV_CHD_LAST || (uint32_t)no == want || (want == ACHV_CHD_DATA && data) || (want == ACHV_CHD_LARGEST && data && len > best)) {
            d->lba = lba; d->at = at; d->len = best = len;
            snprintf(type, 16, "%s", ty);
            found = 1;
            if (want != ACHV_CHD_LAST && want != ACHV_CHD_LARGEST) break;
        }
        lba += (uint32_t)frames; at += ((uint32_t)frames + 3) / 4 * 4;
    }
    if (!found && !m[0] && at == 0 && d->unit == 2048 && (want == 1 || want >= ACHV_CHD_LARGEST)) { d->len = d->count; type[0] = '\0'; found = 1; }   /* a DVD or UMD: no list */
    return found;
}

void *achv_chd_open(const char *path, uint32_t track) {
    static const uint8_t SYNC[12] = {0, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 0};
    disc_t *d = calloc(1, sizeof(*d));
    if (!d) return NULL;
    char type[16] = "";
    const chd_header *h = chd_open(path, CHD_OPEN_READ, NULL, &d->f) == CHDERR_NONE ? chd_get_header(d->f) : NULL;
    if (!h || h->unitbytes < 2048 || h->unitbytes > 4096 || h->hunkbytes < h->unitbytes || h->hunkbytes > 1u << 24 || !(d->hunk = malloc(h->hunkbytes))) { achv_chd_close(d); return NULL; }
    d->unit = h->unitbytes; d->per = h->hunkbytes / h->unitbytes; d->have = UINT32_MAX;
    uint64_t n = (uint64_t)h->totalhunks * d->per;
    d->count = n > UINT32_MAX ? UINT32_MAX : (uint32_t)n;
    const uint8_t *s = find_track(d, track, type) ? unit_at(d, d->at) : NULL;   /* where the 2048 bytes begin in its sectors */
    if (!s) { achv_chd_close(d); return NULL; }
    if (d->unit >= 2352 && !memcmp(s, SYNC, 12)) d->skip = s[15] == 2 ? 24 : 16;
    else if (d->unit >= 2336 && !strncmp(type, "MODE2", 5) && !strstr(type, "FORM1")) d->skip = 8;
    return d;
}

uint32_t achv_chd_first(void *p) { return ((disc_t *)p)->lba; }

size_t achv_chd_read(void *p, uint32_t sector, void *buf, size_t n) {
    disc_t *d = p;
    if (sector < d->lba || sector - d->lba >= d->len) return 0;
    const uint8_t *s = unit_at(d, d->at + (sector - d->lba));
    if (!s) return 0;
    if (n > 2048) n = 2048;
    memcpy(buf, s + d->skip, n);
    return n;
}
