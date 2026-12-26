/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Internals shared by music_tags.c (reader, text, ID3, MP3) and
 * music_tags_xiph.c (FLAC, Ogg, Vorbis comments, WAV). */

#include "music_tags.h"

#include <stddef.h>
#include <stdint.h>

#define MT_WIN (64 * 1024)   /* read window: one Ogg page (<= 65 307 bytes) fits */

/* Windowed reader over a file (or, with mem = 1, over buf alone). */
typedef struct {
    int            fd;
    int64_t        size;     /* source size */
    unsigned char *buf;
    size_t         cap;
    int64_t        boff;     /* source offset of buf[0] */
    size_t         blen;
    int64_t        budget;   /* bytes we may still read from the file */
    int            mem;
} mt_rd_t;

/* Picture search (NULL = text-only scan). */
typedef struct {
    unsigned char *data;
    size_t         len;
    int            type;     /* APIC picture type of data, -1 = none yet */
    size_t         max;      /* refuse larger payloads */
    int            done;     /* front cover found: stop looking */
} mt_pic_t;

/* Scan may stop: no picture wanted any more. */
#define MT_PIC_FINISHED(pic) ((pic) && (pic)->done)

/* Pointer to source bytes [off, off + n), refilling the window; NULL when out
 * of range, over budget or n > cap. Valid until the next mt_get call. */
const unsigned char *mt_get(mt_rd_t *rd, int64_t off, size_t n);
/* Copy [off, off + n) straight into dst (counts against the budget). 0 = ok. */
int mt_read_into(mt_rd_t *rd, int64_t off, void *dst, size_t n);

uint32_t mt_be32(const unsigned char *p);
uint32_t mt_be24(const unsigned char *p);
uint32_t mt_le32(const unsigned char *p);
uint64_t mt_le64(const unsigned char *p);

/* UTF-8 (invalid bytes read as Latin-1) / Latin-1 text into dst unless dst is
 * already set. Control characters become spaces; the result is trimmed. */
void mt_put_utf8(char *dst, size_t cap, const unsigned char *s, size_t n);
void mt_put_latin1(char *dst, size_t cap, const unsigned char *s, size_t n);
int  mt_num(const char *s);   /* leading integer ("03/12" -> 3), 0 if none */
void mt_num_field(int *dst, const char *s, int max);   /* sets *dst once, clamped to 0..max */

int  mt_pic_want(const mt_pic_t *pic, int type);
/* ReplayGain / R128 key (any case, kn bytes) with its text value into *t. */
void mt_rg_field(mtag_t *t, const unsigned char *key, size_t kn, const char *val);
void mt_pic_take(mt_pic_t *pic, unsigned char *data, size_t len, int type);   /* owns data */

/* Format parsers; each returns 1 when its signature matched at `off`. */
int mt_id3v2(mt_rd_t *rd, int64_t off, mtag_t *t, mt_pic_t *pic, int64_t *tag_end);
int mt_flac(mt_rd_t *rd, int64_t off, mtag_t *t, mt_pic_t *pic, int want_dur);
int mt_ogg(mt_rd_t *rd, mtag_t *t, mt_pic_t *pic, int want_dur);
int mt_wav(mt_rd_t *rd, mtag_t *t);
void mt_vorbis_comment(const unsigned char *p, size_t n, mtag_t *t, mt_pic_t *pic);
