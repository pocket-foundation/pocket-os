/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/ebook/ebook_zip.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <zlib.h>

#define EOCD_MIN    22
#define EOCD_SCAN   (65535 + EOCD_MIN)
#define CD_MAX      (4u * 1024 * 1024)   /* central directory bytes */
#define ENT_MAX     8192
#define IN_CHUNK    16384

static uint16_t rd16(const unsigned char *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int read_at(FILE *f, long off, void *buf, size_t n) {
    if (off < 0 || fseek(f, off, SEEK_SET) != 0) return -1;
    return fread(buf, 1, n, f) == n ? 0 : -1;
}

void ez_close(ez_zip_t *z) {
    if (!z) return;
    free(z->ent);
    free(z->names);
    memset(z, 0, sizeof(*z));
}

static int parse_cd(ez_zip_t *z, const unsigned char *cd, uint32_t cd_size, int count) {
    z->ent = calloc((size_t)count, sizeof(ez_entry_t));
    z->names = malloc(cd_size + 1);
    if (!z->ent || !z->names) return -1;
    size_t pos = 0, npos = 0;
    for (int i = 0; i < count; ++i) {
        if (pos + 46 > cd_size || rd32(cd + pos) != 0x02014b50u) break;
        const unsigned char *h = cd + pos;
        uint32_t nlen = rd16(h + 28), xlen = rd16(h + 30), clen = rd16(h + 32);
        if (pos + 46 + nlen + xlen + clen > cd_size) break;
        ez_entry_t *e = &z->ent[z->n];
        e->flags = rd16(h + 8);
        e->method = rd16(h + 10);
        e->crc = rd32(h + 16);
        e->csize = rd32(h + 20);
        e->usize = rd32(h + 24);
        e->lho = rd32(h + 42);
        int ok = nlen > 0 && memchr(h + 46, 0, nlen) == NULL && npos + nlen + 1 <= cd_size + 1;
        if (e->csize == 0xFFFFFFFFu || e->usize == 0xFFFFFFFFu || e->lho == 0xFFFFFFFFu) ok = 0;  /* ZIP64 */
        if (ok) {
            memcpy(z->names + npos, h + 46, nlen);
            z->names[npos + nlen] = '\0';
            e->name = z->names + npos;
            npos += nlen + 1;
            z->n++;
        }
        pos += 46 + nlen + xlen + clen;
    }
    return z->n > 0 ? 0 : -1;
}

int ez_open(ez_zip_t *z, const char *path) {
    memset(z, 0, sizeof(*z));
    snprintf(z->path, sizeof(z->path), "%s", path);
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    int rc = -1;
    unsigned char *tail = NULL, *cd = NULL;
    if (fseek(f, 0, SEEK_END) != 0) goto out;
    z->fsize = ftell(f);
    if (z->fsize < EOCD_MIN) goto out;
    long tl = z->fsize < EOCD_SCAN ? z->fsize : EOCD_SCAN;
    tail = malloc((size_t)tl);
    if (!tail || read_at(f, z->fsize - tl, tail, (size_t)tl) != 0) goto out;
    long e = -1;
    for (long i = tl - EOCD_MIN; i >= 0; --i)
        if (rd32(tail + i) == 0x06054b50u) { e = i; break; }
    if (e < 0) goto out;
    int count = rd16(tail + e + 10);
    uint32_t cd_size = rd32(tail + e + 12), cd_off = rd32(tail + e + 16);
    long eocd_abs = z->fsize - tl + e;
    if (count <= 0 || count > ENT_MAX || cd_size < 46 || cd_size > CD_MAX) goto out;
    if ((long)cd_off + (long)cd_size > eocd_abs) goto out;
    cd = malloc(cd_size);
    if (!cd || read_at(f, (long)cd_off, cd, cd_size) != 0) goto out;
    rc = parse_cd(z, cd, cd_size, count);
out:
    free(tail);
    free(cd);
    fclose(f);
    if (rc != 0) ez_close(z);
    return rc;
}

int ez_find(const ez_zip_t *z, const char *name) {
    if (!z || !name) return -1;
    for (int i = 0; i < z->n; ++i) if (strcmp(z->ent[i].name, name) == 0) return i;
    for (int i = 0; i < z->n; ++i) if (strcasecmp(z->ent[i].name, name) == 0) return i;
    return -1;
}

static int inflate_into(FILE *f, uint32_t csize, unsigned char *out, uint32_t usize) {
    unsigned char in[IN_CHUNK];
    z_stream s;
    memset(&s, 0, sizeof(s));
    if (inflateInit2(&s, -MAX_WBITS) != Z_OK) return -1;
    s.next_out = out;
    s.avail_out = usize;
    uint32_t left = csize;
    int zr = Z_OK;
    while (zr != Z_STREAM_END) {
        if (s.avail_in == 0) {
            if (left == 0) break;
            uInt n = left < IN_CHUNK ? left : IN_CHUNK;
            if (fread(in, 1, n, f) != n) break;
            left -= n;
            s.next_in = in;
            s.avail_in = n;
        }
        zr = inflate(&s, Z_NO_FLUSH);
        if (zr == Z_STREAM_END) break;
        if (zr != Z_OK) break;                     /* data / memory / buffer error */
        if (s.avail_out == 0 && s.avail_in > 0) break;   /* lies about usize */
    }
    uLong total = s.total_out;
    inflateEnd(&s);
    return (zr == Z_STREAM_END && total == usize) ? 0 : -1;
}

char *ez_read(const ez_zip_t *z, int idx, size_t cap, size_t *out_len) {
    if (out_len) *out_len = 0;
    if (!z || idx < 0 || idx >= z->n) return NULL;
    const ez_entry_t *e = &z->ent[idx];
    if (e->usize > cap || (e->flags & 1u)) return NULL;          /* too big / encrypted */
    if (e->method != 0 && e->method != 8) return NULL;
    if (e->method == 0 && e->csize != e->usize) return NULL;
    FILE *f = fopen(z->path, "rb");
    if (!f) return NULL;
    char *buf = NULL;
    unsigned char lh[30];
    if (read_at(f, (long)e->lho, lh, sizeof(lh)) != 0 || rd32(lh) != 0x04034b50u) goto fail;
    long data = (long)e->lho + 30 + rd16(lh + 26) + rd16(lh + 28);
    if (data + (long)e->csize > z->fsize || fseek(f, data, SEEK_SET) != 0) goto fail;
    buf = malloc((size_t)e->usize + 1);
    if (!buf) goto fail;
    if (e->method == 0) {
        if (e->usize && fread(buf, 1, e->usize, f) != e->usize) goto fail;
    } else if (inflate_into(f, e->csize, (unsigned char *)buf, e->usize) != 0) {
        goto fail;
    }
    if ((uint32_t)crc32(0L, (const Bytef *)buf, e->usize) != e->crc) goto fail;
    buf[e->usize] = '\0';
    fclose(f);
    if (out_len) *out_len = e->usize;
    return buf;
fail:
    free(buf);
    fclose(f);
    return NULL;
}
