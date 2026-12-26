/* SPDX-License-Identifier: AGPL-3.0-only */
/* Search index files: folding, ranking, build (atomic rewrite) and the
 * streaming scan with a bounded top-N (search_index.h). */
#define _POSIX_C_SOURCE 200809L
#include "domains/search/search_index.h"
#include "core/dev_mode.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define SI_VERSION "psi4"   /* psi4: book titles, files without typed duplicates */

/* U+00C0..U+00FF and U+0100..U+017F to ASCII; '*' = two letters (see wide()). */
static const char LAT1[] = "aaaaaa*ceeeeiiiidnoooooxouuuuy**aaaaaa*ceeeeiiiidnooooo/ouuuuy*y";
static const char LATA[] = "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiiiijjkkkllllllllllnnnnnnnnnoooooooorrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs";

static const char *wide(unsigned cp) {
    switch (cp) {
    case 0xC6: case 0xE6: return "ae";
    case 0xDE: case 0xFE: return "th";
    case 0xDF: return "ss";
    default: return "";
    }
}

size_t si_fold(const char *in, char *out, size_t cap) {
    size_t j = 0;
    if (!cap) return 0;
    const unsigned char *s = (const unsigned char *)(in ? in : "");
    while (*s && j + 3 < cap) {
        unsigned c = *s, cp = 0;
        int len = 1;
        if (c < 0x80) {
            out[j++] = (c == '_') ? ' ' : (char)tolower((int)c);
            s++;
            continue;
        }
        if ((c & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) { cp = ((c & 0x1F) << 6) | (s[1] & 0x3F); len = 2; }
        if (len == 2 && cp >= 0xC0 && cp <= 0x17F) {
            char m = cp < 0x100 ? LAT1[cp - 0xC0] : LATA[cp - 0x100];
            if (m == '*') { const char *w = wide(cp); out[j++] = w[0]; out[j++] = w[1]; }
            else out[j++] = m;
            s += 2;
            continue;
        }
        /* anything else (CJK, symbols, invalid bytes): copied unchanged */
        out[j++] = (char)*s++;
    }
    out[j] = '\0';
    return j;
}

static int word_char(unsigned char c) { return isalnum(c) || c >= 0x80; }

int si_rank(const char *key, const char *q) {
    if (!q || !q[0]) return 0;
    const char *p = strstr(key, q);
    if (!p) return 0;
    if (p == key) return 3;
    for (; p; p = strstr(p + 1, q))
        if (!word_char((unsigned char)p[-1])) return 2;
    return 1;
}

int si_score(int rank, int boosted, size_t name_len) {
    int lp = name_len > 200 ? 200 : (int)name_len;
    return rank * 10000 + (boosted ? 3000 : 0) + (200 - lp);
}

void si_top_add(si_top_t *t, const si_hit_t *h) {
    t->total++;
    int i = t->n;
    if (t->n == SI_TOP) {
        if (h->score <= t->hits[SI_TOP - 1].score) return;
        i = SI_TOP - 1;
    } else t->n++;
    while (i > 0 && t->hits[i - 1].score < h->score) { t->hits[i] = t->hits[i - 1]; --i; }   /* stable: after equals */
    t->hits[i] = *h;
}

uint32_t si_hash(const char *s) {
    uint32_t h = 2166136261u;
    for (; s && *s; ++s) h = (h ^ (unsigned char)*s) * 16777619u;
    return h;
}

const char *si_dir(void) {
    static char dir[512];
    if (dir[0]) return dir;
    const char *ov = getenv("POCKETOS_SEARCH_DIR");   /* tests, bench */
    if (ov && ov[0]) snprintf(dir, sizeof(dir), "%.500s", ov);
    else if (dev_snapshot_active()) snprintf(dir, sizeof(dir), "/tmp/pocketos-search-snap");   /* never the card */
    else {
        const char *root = getenv("POCKET_FILES_ROOT");
        if (!root || !root[0]) root = "/mnt/SD1";
        char base[512];
        snprintf(base, sizeof(base), "%.480s/.pocketos", root);
        if (mkdir(base, 0755) != 0 && errno != EEXIST) return "";
        snprintf(dir, sizeof(dir), "%.490s/search", base);
    }
    if (mkdir(dir, 0755) != 0 && errno != EEXIST) { dir[0] = '\0'; return ""; }
    return dir;
}

static int idx_path(int kind, char *out, size_t cap) {
    const char *d = si_dir();
    if (!d[0]) return -1;
    int n = snprintf(out, cap, "%s/%s.idx", d, si_kind_name(kind));
    return (n > 0 && (size_t)n < cap) ? 0 : -1;
}

int si_fresh(int kind) {
    char p[600], line[96];
    if (idx_path(kind, p, sizeof(p))) return 0;
    FILE *f = fopen(p, "r");
    if (!f) return 0;
    int ok = fgets(line, sizeof(line), f) != NULL;
    fclose(f);
    char want[96];
    snprintf(want, sizeof(want), "#" SI_VERSION " %s %016llx ", si_kind_name(kind), (unsigned long long)si_src_stamp(kind));
    return ok && strncmp(line, want, strlen(want)) == 0;
}

typedef struct { FILE *f; int n; } build_t;

static void put_field(FILE *f, const char *s) {
    for (; s && *s; ++s) fputc((*s == '\t' || *s == '\n' || *s == '\r') ? ' ' : *s, f);
}

static void emit(void *u, const char *extra, const char *name, const char *sub, const char *path) {
    build_t *b = u;
    char key[SI_NAME * 2 + 8];
    size_t k = si_fold(name, key, sizeof(key));
    if (extra && extra[0] && k + 2 < sizeof(key)) { key[k++] = ' '; si_fold(extra, key + k, sizeof(key) - k); }
    put_field(b->f, key);   fputc('\t', b->f);
    put_field(b->f, name);  fputc('\t', b->f);
    put_field(b->f, sub);   fputc('\t', b->f);
    put_field(b->f, path);  fputc('\n', b->f);
    b->n++;
}

int si_build(int kind) {
    char p[600], tmp[640];
    if (idx_path(kind, p, sizeof(p))) return -1;
    uint64_t stamp = si_src_stamp(kind);   /* before the walk: a change during it rebuilds next time */
    snprintf(tmp, sizeof(tmp), "%s.%ld.tmp", p, (long)getpid());
    build_t b = {fopen(tmp, "w"), 0};
    if (!b.f) return -1;
    /* header padded to a fixed width, rewritten with the count at the end */
    fprintf(b.f, "#" SI_VERSION " %s %016llx %10d\n", si_kind_name(kind), (unsigned long long)stamp, 0);
    char roots[8][SI_PATH];
    int nr = si_src_roots(kind, roots, 8);
    for (int i = 0; i < nr; ++i) si_src_walk(kind, roots[i], emit, &b);
    int ok = fflush(b.f) == 0 && fseek(b.f, 0, SEEK_SET) == 0 &&
             fprintf(b.f, "#" SI_VERSION " %s %016llx %10d\n", si_kind_name(kind), (unsigned long long)stamp, b.n) > 0;
    ok = (fclose(b.f) == 0) && ok;
    if (!ok || rename(tmp, p) != 0) { remove(tmp); return -1; }
    return b.n;
}

/* Bounded copy that cuts at a UTF-8 boundary. */
static void cpy(char *d, size_t cap, const char *s) {
    size_t n = strlen(s);
    if (n >= cap) { n = cap - 1; while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) --n; }
    memcpy(d, s, n);
    d[n] = '\0';
}

static int boosted(uint32_t h, const uint32_t *b, int n) {
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (b[mid] == h) return 1;
        if (b[mid] < h) lo = mid + 1; else hi = mid - 1;
    }
    return 0;
}

int si_scan(int kind, const char *fq, const uint32_t *boost, int nboost, si_top_t *top) {
    char p[600], line[1400];
    if (idx_path(kind, p, sizeof(p))) return -1;
    FILE *f = fopen(p, "r");
    if (!f) return -1;
    if (!fgets(line, sizeof(line), f)) { fclose(f); return -1; }   /* header */
    while (fgets(line, sizeof(line), f)) {
        char *t1 = strchr(line, '\t');
        if (!t1) continue;
        *t1 = '\0';
        int rank = si_rank(line, fq);
        if (!rank) continue;
        char *name = t1 + 1, *t2 = strchr(name, '\t');
        if (!t2) continue;
        *t2 = '\0';
        char *sub = t2 + 1, *t3 = strchr(sub, '\t');
        if (!t3) continue;
        *t3 = '\0';
        char *path = t3 + 1;
        path[strcspn(path, "\n")] = '\0';
        si_hit_t h;
        h.kind = kind;
        h.ref = -1;
        h.score = si_score(rank, nboost > 0 && boosted(si_hash(path), boost, nboost), strlen(name));
        if (top->n == SI_TOP && h.score <= top->hits[SI_TOP - 1].score) { top->total++; continue; }
        cpy(h.name, sizeof(h.name), name);
        cpy(h.sub, sizeof(h.sub), sub);
        cpy(h.path, sizeof(h.path), path);
        si_top_add(top, &h);
    }
    fclose(f);
    return 0;
}
