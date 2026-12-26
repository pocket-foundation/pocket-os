/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/ebook/ebook_arc.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#ifdef POCKET_HAVE_LIBARCHIVE
#include <archive.h>
#include <archive_entry.h>
#define NAMES_CAP (2u * 1024 * 1024)
#endif

typedef struct { const char *name; int ord; } pg_t;

int ca_natcmp(const char *a, const char *b) {
    while (*a && *b) {
        if (isdigit((unsigned char)*a) && isdigit((unsigned char)*b)) {
            while (*a == '0') ++a;
            while (*b == '0') ++b;
            size_t la = 0, lb = 0;
            while (isdigit((unsigned char)a[la])) ++la;
            while (isdigit((unsigned char)b[lb])) ++lb;
            if (la != lb) return la < lb ? -1 : 1;
            int c = strncmp(a, b, la);
            if (c) return c;
            a += la; b += lb;
            continue;
        }
        int ca = tolower((unsigned char)*a), cb = tolower((unsigned char)*b);
        if (ca != cb) return ca < cb ? -1 : 1;
        ++a; ++b;
    }
    return *a ? 1 : *b ? -1 : 0;
}

static int pg_cmp(const void *x, const void *y) {
    const pg_t *p = x, *q = y;
    int c = ca_natcmp(p->name, q->name);
    return c ? c : (p->ord < q->ord ? -1 : p->ord > q->ord);
}

/* Page images only: known extension, no macOS resource forks or dot files. */
static int is_page(const char *name) {
    if (!name || !name[0] || strstr(name, "__MACOSX/")) return 0;
    const char *base = strrchr(name, '/');
    base = base ? base + 1 : name;
    if (base[0] == '.' || base[0] == '\0') return 0;
    const char *ext = strrchr(base, '.');
    if (!ext) return 0;
    static const char *const ok[] = {".jpg", ".jpeg", ".png", ".gif", ".bmp"};
    for (size_t i = 0; i < sizeof(ok) / sizeof(ok[0]); ++i) if (!strcasecmp(ext, ok[i])) return 1;
    return 0;
}

static const char *ext_of(const char *path) {
    const char *e = strrchr(path, '.');
    return e ? e : "";
}

int ca_supported(const char *path) {
    const char *e = ext_of(path);
    if (!strcasecmp(e, ".cbz")) return 1;
#ifdef POCKET_HAVE_LIBARCHIVE
    if (!strcasecmp(e, ".cbr") || !strcasecmp(e, ".cb7") || !strcasecmp(e, ".cbt")) return 1;
#endif
    return 0;
}

void ca_close(ca_t *a) {
    if (!a) return;
    ez_close(&a->z);
    free(a->ord);
    free(a->names);
    memset(a, 0, sizeof(*a));
}

/* Sorts the collected pages and keeps their ordinals. */
static int finish(ca_t *a, pg_t *pg, int n) {
    if (n <= 0) return -1;
    qsort(pg, (size_t)n, sizeof(pg_t), pg_cmp);
    a->ord = malloc(sizeof(int) * (size_t)n);
    if (!a->ord) return -1;
    for (int i = 0; i < n; ++i) a->ord[i] = pg[i].ord;
    a->n = n;
    return 0;
}

static int open_zip(ca_t *a) {
    a->zip = 1;
    if (ez_open(&a->z, a->path) != 0) return -1;
    pg_t *pg = malloc(sizeof(pg_t) * (size_t)a->z.n);
    if (!pg) return -1;
    int n = 0;
    for (int i = 0; i < a->z.n && n < CA_MAX_PAGES; ++i) {
        const ez_entry_t *e = &a->z.ent[i];
        if (is_page(e->name) && e->usize > 0 && e->usize <= CA_PAGE_CAP) pg[n++] = (pg_t){e->name, i};
    }
    int rc = finish(a, pg, n);
    free(pg);
    return rc;
}

#ifdef POCKET_HAVE_LIBARCHIVE
/* ARCHIVE_WARN = usable (a name the locale can't convert), not the end. */
static int ar_ok(int rc) { return rc == ARCHIVE_OK || rc == ARCHIVE_WARN; }

static struct archive *ar_open(const char *path) {
    struct archive *ar = archive_read_new();
    if (!ar) return NULL;
    archive_read_support_format_rar(ar);
    archive_read_support_format_rar5(ar);
    archive_read_support_format_7zip(ar);
    archive_read_support_format_tar(ar);
    archive_read_support_filter_all(ar);
    if (archive_read_open_filename(ar, path, 16384) != ARCHIVE_OK) { archive_read_free(ar); return NULL; }
    return ar;
}

static int open_libarchive(ca_t *a) {
    struct archive *ar = ar_open(a->path);
    if (!ar) return -1;
    a->names = malloc(NAMES_CAP);
    pg_t *pg = malloc(sizeof(pg_t) * CA_MAX_PAGES);
    size_t used = 0;
    int n = 0, ord = 0, rc = -1;
    struct archive_entry *e;
    while (a->names && pg && n < CA_MAX_PAGES && ar_ok(archive_read_next_header(ar, &e))) {
        const char *nm = archive_entry_pathname(e);
        if (!nm) nm = archive_entry_pathname_utf8(e);
        int64_t sz = archive_entry_size(e);
        size_t nl = nm ? strlen(nm) : 0;
        unsigned ft = (unsigned)archive_entry_filetype(e);   /* 0: some RAR writers set no type bits */
        if ((ft == AE_IFREG || ft == 0) && is_page(nm) && sz > 0 && sz <= (int64_t)CA_PAGE_CAP
            && used + nl + 1 <= NAMES_CAP) {
            memcpy(a->names + used, nm, nl + 1);
            pg[n++] = (pg_t){NULL, ord};
            pg[n - 1].name = (const char *)(uintptr_t)used;   /* offset; fixed up below */
            used += nl + 1;
        }
        ++ord;
        if (!ar_ok(archive_read_data_skip(ar))) break;
    }
    archive_read_free(ar);
    if (pg) {
        for (int i = 0; i < n; ++i) pg[i].name = a->names + (uintptr_t)pg[i].name;
        rc = finish(a, pg, n);
    }
    free(pg);
    return rc;
}

static unsigned char *read_libarchive(const ca_t *a, int ord, size_t cap, size_t *out_len) {
    struct archive *ar = ar_open(a->path);
    if (!ar) return NULL;
    unsigned char *buf = NULL;
    struct archive_entry *e;
    for (int i = 0; ar_ok(archive_read_next_header(ar, &e)); ++i) {
        if (i < ord) { if (!ar_ok(archive_read_data_skip(ar))) break; continue; }
        int64_t sz = archive_entry_size(e);
        if (sz <= 0 || sz > (int64_t)cap) break;
        buf = malloc((size_t)sz + 1);
        if (!buf) break;
        size_t got = 0;
        while (got < (size_t)sz) {
            la_ssize_t r = archive_read_data(ar, buf + got, (size_t)sz - got);
            if (r <= 0) break;
            got += (size_t)r;
        }
        if (got != (size_t)sz) { free(buf); buf = NULL; break; }
        *out_len = got;
        break;
    }
    archive_read_free(ar);
    return buf;
}
#endif

int ca_open(ca_t *a, const char *path) {
    memset(a, 0, sizeof(*a));
    snprintf(a->path, sizeof(a->path), "%s", path);
    int rc = -1;
    if (!strcasecmp(ext_of(path), ".cbz")) rc = open_zip(a);
#ifdef POCKET_HAVE_LIBARCHIVE
    else if (ca_supported(path)) rc = open_libarchive(a);
#endif
    if (rc != 0) ca_close(a);
    return rc;
}

unsigned char *ca_read(const ca_t *a, int page, size_t cap, size_t *out_len) {
    *out_len = 0;
    if (!a || page < 0 || page >= a->n) return NULL;
    if (a->zip) return (unsigned char *)ez_read(&a->z, a->ord[page], cap, out_len);
#ifdef POCKET_HAVE_LIBARCHIVE
    return read_libarchive(a, a->ord[page], cap, out_len);
#else
    return NULL;
#endif
}
