/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Minimal read-only ZIP reader for EPUB (zlib raw inflate). Only the central
 * directory is kept in RAM; entries are inflated one at a time on request.
 * Every size and offset is bounds-checked against the file; ZIP64, encrypted
 * and non-deflate entries are refused. */
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *name;     /* NUL-terminated, points into ez_zip_t.names */
    uint32_t    csize, usize, lho, crc;
    uint16_t    method, flags;
} ez_entry_t;

typedef struct {
    char        path[512];
    long        fsize;
    ez_entry_t *ent;
    int         n;
    char       *names;
} ez_zip_t;

int   ez_open(ez_zip_t *z, const char *path);   /* 0 on success */
void  ez_close(ez_zip_t *z);
/* Entry index for an exact name (falls back to a case-insensitive match), or -1. */
int   ez_find(const ez_zip_t *z, const char *name);
/* Inflates entry `idx` into a malloc'd NUL-terminated buffer. NULL when the
 * entry is larger than `cap` bytes, corrupt, or fails its CRC. */
char *ez_read(const ez_zip_t *z, int idx, size_t cap, size_t *out_len);
