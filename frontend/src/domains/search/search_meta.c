/* SPDX-License-Identifier: AGPL-3.0-only */
/* Book titles for search: read-only use of the reader's title / author cache
 * (<files root>/.pocketos/reader/<key>.meta, written by the reader's shelf;
 * format and key owned by domains/ebook/ebook_store.c: FNV-1a 64 over the
 * path, then the file's size and mtime as int64). A book the shelf has never
 * listed keeps its file name. Snapshot mode reads nothing, like the reader. */
#define _POSIX_C_SOURCE 200809L
#include "domains/search/search_index.h"
#include "core/dev_mode.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

static uint64_t fnv(uint64_t h, const void *p, size_t n) {
    const unsigned char *s = p;
    for (size_t i = 0; i < n; ++i) h = (h ^ s[i]) * 1099511628211ull;
    return h;
}

static void reader_dir(char *o, size_t c) {
    const char *root = getenv("POCKET_FILES_ROOT");
    snprintf(o, c, "%s/.pocketos/reader", (root && root[0]) ? root : "/mnt/SD1");
}

static void line(FILE *f, char *out, size_t cap) {
    out[0] = '\0';
    if (!fgets(out, (int)cap, f)) return;
    if (!strchr(out, '\n')) { int c; while ((c = fgetc(f)) != EOF && c != '\n') {} }   /* long line: skip its rest */
    out[strcspn(out, "\r\n")] = '\0';
}

int si_book_meta(const char *path, char *title, size_t tcap, char *author, size_t acap) {
    title[0] = author[0] = '\0';
    struct stat st;
    if (dev_snapshot_active() || stat(path, &st) != 0) return 0;
    int64_t sz = (int64_t)st.st_size, mt = (int64_t)st.st_mtime;
    uint64_t h = fnv(fnv(fnv(1469598103934665603ull, path, strlen(path)), &sz, sizeof(sz)), &mt, sizeof(mt));
    char dir[480], p[560], tag[16];
    reader_dir(dir, sizeof(dir));
    snprintf(p, sizeof(p), "%s/%016llx.meta", dir, (unsigned long long)h);
    FILE *f = fopen(p, "r");
    if (!f) return 0;
    line(f, tag, sizeof(tag));
    line(f, title, tcap);
    line(f, author, acap);
    fclose(f);
    if (strcmp(tag, "pocketos-meta1") != 0) { title[0] = author[0] = '\0'; return 0; }
    return 1;
}

void si_book_row(const char *path, char *disp, size_t dc, char *extra, size_t ec, char *sub, size_t sc) {
    char t[SI_NAME], a[SI_SUB];
    const char *e = strrchr(path, '.');
    e = e ? e + 1 : "";
    int got = si_book_meta(path, t, sizeof(t), a, sizeof(a)) && t[0];
    if (got) { snprintf(extra, ec, "%s", disp); snprintf(disp, dc, "%s", t); }
    snprintf(sub, sc, "%s", got && a[0] ? a : !strncasecmp(e, "cb", 2) ? "Comic" : !strcasecmp(e, "pdf") ? "PDF document"
                                                                         : "Unknown author");
}

uint64_t si_book_meta_stamp(void) {   /* new titles cached since the books index was built */
    char dir[480];
    struct stat st;
    if (dev_snapshot_active()) return 0;
    reader_dir(dir, sizeof(dir));
    if (stat(dir, &st) != 0) return 0;
    int64_t mt = (int64_t)st.st_mtime;
    return fnv(1469598103934665603ull, &mt, sizeof(mt));
}
