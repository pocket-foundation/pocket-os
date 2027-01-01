/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/ebook/ebook_store.h"
#include "core/dev_mode.h"
#include "core/fsx.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define COV_BYTES (ES_COV_W * ES_COV_H * 3)

static uint64_t fnv(uint64_t h, const void *p, size_t n) {
    const unsigned char *s = p;
    for (size_t i = 0; i < n; ++i) h = (h ^ s[i]) * 1099511628211ull;
    return h;
}

/* Cache file path for `book`; with_stat keys on size + mtime too. 0 = ok. */
static int cache_path(const char *book, int with_stat, const char *ext, char *out, size_t cap, int mk) {
    if (dev_snapshot_active()) return -1;
    const char *root = getenv("POCKET_FILES_ROOT");
    char dir[512];
    snprintf(dir, sizeof(dir), "%s/.pocketos", (root && root[0]) ? root : "/mnt/SD1");
    if (mk && mkdir(dir, 0755) != 0 && errno != EEXIST) return -1;
    size_t dl = strlen(dir);
    snprintf(dir + dl, sizeof(dir) - dl, "/reader");
    if (mk && mkdir(dir, 0755) != 0 && errno != EEXIST) return -1;
    uint64_t h = fnv(1469598103934665603ull, book, strlen(book));
    if (with_stat) {
        struct stat st;
        if (stat(book, &st) != 0) return -1;
        int64_t sz = (int64_t)st.st_size, mt = (int64_t)st.st_mtime;
        h = fnv(h, &sz, sizeof(sz));
        h = fnv(h, &mt, sizeof(mt));
    }
    int n = snprintf(out, cap, "%s/%016llx.%s", dir, (unsigned long long)h, ext);
    return (n > 0 && (size_t)n < cap) ? 0 : -1;
}

int es_state_load(const char *book, es_state_t *st) {
    memset(st, 0, sizeof(*st));
    char p[600], line[160];
    if (cache_path(book, 0, "pos", p, sizeof(p), 0)) return 0;
    FILE *f = fopen(p, "r");
    if (!f) return 0;
    int ok = 0, ch = 0, pm = 0, fl = 0, n;
    unsigned long o = 0;
    if (fgets(line, sizeof(line), f)) {
        if (sscanf(line, "v2 %d %lu %d %d", &ch, &o, &pm, &fl) == 4) ok = 1;
        else if (sscanf(line, "v1 %d %lu %d", &ch, &o, &pm) == 3) { ok = 1; fl = 0; }
    }
    if (ok && (ch < 0 || pm < 0 || pm > 1000)) ok = 0;
    while (ok && st->nmarks < ES_MAX_MARKS && fgets(line, sizeof(line), f)) {
        es_mark_t *m = &st->mark[st->nmarks];
        int mc = 0, mp = 0; unsigned long mo = 0;
        line[strcspn(line, "\r\n")] = '\0';
        if (sscanf(line, "m %d %lu %d %n", &mc, &mo, &mp, &n) < 3 || mc < 0 || mp < 0 || mp > 1000) continue;
        m->ch = mc; m->off = (uint32_t)mo; m->pm = mp;
        snprintf(m->label, sizeof(m->label), "%s", line + n);
        st->nmarks++;
    }
    fclose(f);
    if (!ok) { memset(st, 0, sizeof(*st)); return 0; }
    st->ch = ch; st->off = (uint32_t)o; st->pm = pm; st->flags = fl;
    return 1;
}

void es_state_save(const char *book, const es_state_t *st) {
    char p[600];
    if (cache_path(book, 0, "pos", p, sizeof(p), 1)) return;
    char *buf = malloc(128 + (size_t)ES_MAX_MARKS * 128);
    if (!buf) return;
    size_t n = (size_t)snprintf(buf, 128, "v2 %d %lu %d %d\n", st->ch, (unsigned long)st->off, st->pm, st->flags);
    for (int i = 0; i < st->nmarks && i < ES_MAX_MARKS; ++i) {
        const es_mark_t *m = &st->mark[i];
        char lab[sizeof(m->label)];
        snprintf(lab, sizeof(lab), "%s", m->label);
        for (char *c = lab; *c; ++c) if (*c == '\n' || *c == '\r') *c = ' ';
        n += (size_t)snprintf(buf + n, 128, "m %d %lu %d %s\n", m->ch, (unsigned long)m->off, m->pm, lab);
    }
    fsx_write(p, buf, n, NULL, 0, 1);
    free(buf);
}

time_t es_when(const char *book) {
    char p[600];
    struct stat s;
    return cache_path(book, 0, "pos", p, sizeof(p), 0) == 0 && stat(p, &s) == 0 ? s.st_mtime : 0;
}

int es_pos_load(const char *book, int *chapter, uint32_t *off, int *permille) {
    es_state_t st;
    if (!es_state_load(book, &st)) return 0;
    *chapter = st.ch; *off = st.off; *permille = st.pm;
    return 1;
}

void es_pos_save(const char *book, int chapter, uint32_t off, int permille) {
    static es_state_t st;   /* main thread only; ~5 KB kept off the stack */
    es_state_load(book, &st);
    st.ch = chapter; st.off = off; st.pm = permille;
    es_state_save(book, &st);
}

static void read_line(FILE *f, char *out, size_t cap) {
    if (!cap) return;
    out[0] = '\0';
    if (!fgets(out, (int)cap, f)) return;
    if (!strchr(out, '\n')) { int c; while ((c = fgetc(f)) != EOF && c != '\n') {} }   /* long title: the author is the next line */
    out[strcspn(out, "\r\n")] = '\0';
}

int es_meta_load(const char *book, char *title, size_t tcap, char *author, size_t acap) {
    char p[600];
    if (cache_path(book, 1, "meta", p, sizeof(p), 0)) return 0;
    FILE *f = fopen(p, "r");
    if (!f) return 0;
    char tag[16];
    read_line(f, tag, sizeof(tag));
    read_line(f, title, tcap);
    read_line(f, author, acap);
    fclose(f);
    return strcmp(tag, "pocketos-meta1") == 0;
}

void es_meta_save(const char *book, const char *title, const char *author) {
    char p[600], buf[512];
    if (cache_path(book, 1, "meta", p, sizeof(p), 1)) return;
    int n = snprintf(buf, sizeof(buf), "pocketos-meta1\n%.200s\n%.200s\n", title, author);
    if (n > 0 && (size_t)n < sizeof(buf)) fsx_write(p, buf, (size_t)n, NULL, 0, 0);
}

int es_cover_load(const char *book, unsigned char *rgb) {
    char p[600];
    if (cache_path(book, 1, "cov", p, sizeof(p), 0)) return -1;
    FILE *f = fopen(p, "rb");
    if (!f) return -1;
    unsigned char hdr[8];
    int rc = -1;
    if (fread(hdr, 1, 8, f) == 8 && memcmp(hdr, "PECV", 4) == 0) {
        int w = hdr[4] | (hdr[5] << 8), h = hdr[6] | (hdr[7] << 8);
        if (w == 0 && h == 0) rc = 0;
        else if (w == ES_COV_W && h == ES_COV_H && fread(rgb, 1, COV_BYTES, f) == COV_BYTES) rc = 1;
    }
    fclose(f);
    return rc;
}

int es_cover2_load(const char *book, int big, unsigned char *rgb, int *w, int *h) {
    char p[600];
    if (cache_path(book, 1, big ? "cv3" : "cv2", p, sizeof(p), 0)) return -1;
    FILE *f = fopen(p, "rb");
    if (!f) return -1;
    unsigned char hdr[8];
    int rc = -1;
    if (fread(hdr, 1, 8, f) == 8 && memcmp(hdr, "PEC2", 4) == 0) {
        *w = hdr[4] | (hdr[5] << 8); *h = hdr[6] | (hdr[7] << 8);
        size_t n = (size_t)*w * (size_t)*h * 3;
        if (*w == 0 && *h == 0) rc = 0;
        else if (*w > 0 && *h > 0 && *w <= (big ? ES_COV3_W : ES_COV2_W) && *h <= (big ? ES_COV3_H : ES_COV2_H) && fread(rgb, 1, n, f) == n) rc = 1;
    }
    fclose(f);
    return rc;
}

void es_cover2_save(const char *book, int big, const unsigned char *rgb, int w, int h) {
    char p[600];
    if (cache_path(book, 1, big ? "cv3" : "cv2", p, sizeof(p), 1)) return;
    unsigned char hdr[8] = {'P', 'E', 'C', '2', 0, 0, 0, 0};
    if (rgb) { hdr[4] = w & 0xFF; hdr[5] = (unsigned char)(w >> 8); hdr[6] = h & 0xFF; hdr[7] = (unsigned char)(h >> 8); }
    fsx_write(p, hdr, sizeof(hdr), rgb, rgb ? (size_t)w * (size_t)h * 3 : 0, 0);
}
