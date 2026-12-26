/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L   /* pread */
/* Tag reader core: windowed file reader, text decoding, ID3v2.2/2.3/2.4,
 * ID3v1, MP3 duration and the two public entry points (music_tags.h). */
#include "music_tags_priv.h"

#include <errno.h>
#include <stdio.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define TAG_BUDGET   (384 * 1024)   /* bytes read per file for text tags + duration */
#define TAG_MEM_CAP  (256 * 1024)   /* a whole-tag-unsynchronised ID3v2.3 tag is loaded up to this */
#define TEXT_MAX     2048           /* bytes of one text frame decoded */
#define MT_MIN_READ  4096           /* smallest window refill */

uint32_t mt_be32(const unsigned char *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
uint32_t mt_be24(const unsigned char *p) { return ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2]; }
uint32_t mt_le32(const unsigned char *p) { return ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0]; }
uint64_t mt_le64(const unsigned char *p) { return ((uint64_t)mt_le32(p + 4) << 32) | mt_le32(p); }

static ssize_t pread_full(int fd, unsigned char *dst, size_t n, int64_t off) {
    size_t got = 0;
    while (got < n) {
        ssize_t r = pread(fd, dst + got, n - got, (off_t)(off + (int64_t)got));
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        got += (size_t)r;
    }
    return (ssize_t)got;
}

const unsigned char *mt_get(mt_rd_t *rd, int64_t off, size_t n) {
    if (off < 0 || n > rd->cap || off > rd->size || (int64_t)n > rd->size - off) return NULL;
    if (off >= rd->boff && off + (int64_t)n <= rd->boff + (int64_t)rd->blen) return rd->buf + (off - rd->boff);
    if (rd->mem) return NULL;
    int64_t want = (int64_t)(n > MT_MIN_READ ? n : MT_MIN_READ);   /* small reads: tags sit in a few KB */
    if (want > (int64_t)rd->cap) want = (int64_t)rd->cap;
    if (want > rd->size - off) want = rd->size - off;
    if (want > rd->budget) want = rd->budget;
    if (want < (int64_t)n) return NULL;
    ssize_t got = pread_full(rd->fd, rd->buf, (size_t)want, off);
    rd->budget -= want;
    rd->blen = 0;
    if (got < (ssize_t)n) return NULL;
    rd->boff = off;
    rd->blen = (size_t)got;
    return rd->buf;
}

int mt_read_into(mt_rd_t *rd, int64_t off, void *dst, size_t n) {
    if (off < 0 || off > rd->size || (int64_t)n > rd->size - off) return -1;
    if (off >= rd->boff && off + (int64_t)n <= rd->boff + (int64_t)rd->blen) {
        memcpy(dst, rd->buf + (off - rd->boff), n);
        return 0;
    }
    if (rd->mem || (int64_t)n > rd->budget) return -1;
    rd->budget -= (int64_t)n;
    return pread_full(rd->fd, dst, n, off) == (ssize_t)n ? 0 : -1;
}

/* ---- text ---------------------------------------------------------------- */

typedef struct { char *d; size_t cap, len; int full; } mt_out_t;

static void out_cp(mt_out_t *o, uint32_t cp) {
    if (o->full || cp == 0xFEFF || (cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF) return;
    if (cp < 0x20 || cp == 0x7F || (cp >= 0x80 && cp < 0xA0)) cp = ' ';
    unsigned char b[4];
    size_t n;
    if (cp < 0x80) { b[0] = (unsigned char)cp; n = 1; }
    else if (cp < 0x800) { b[0] = (unsigned char)(0xC0 | (cp >> 6)); b[1] = (unsigned char)(0x80 | (cp & 0x3F)); n = 2; }
    else if (cp < 0x10000) {
        b[0] = (unsigned char)(0xE0 | (cp >> 12)); b[1] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
        b[2] = (unsigned char)(0x80 | (cp & 0x3F)); n = 3;
    } else {
        b[0] = (unsigned char)(0xF0 | (cp >> 18)); b[1] = (unsigned char)(0x80 | ((cp >> 12) & 0x3F));
        b[2] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F)); b[3] = (unsigned char)(0x80 | (cp & 0x3F)); n = 4;
    }
    if (o->len + n + 1 > o->cap) { o->full = 1; return; }
    memcpy(o->d + o->len, b, n);
    o->len += n;
}

static void out_end(mt_out_t *o) {
    size_t s = 0, e = o->len;
    while (e > 0 && (o->d[e - 1] == ' ' || o->d[e - 1] == ',')) e--;
    while (s < e && o->d[s] == ' ') s++;
    if (s > 0) memmove(o->d, o->d + s, e - s);
    o->d[e - s] = '\0';
}

/* One UTF-8 sequence; invalid input reads one byte as Latin-1. */
static size_t utf8_dec(const unsigned char *s, size_t n, uint32_t *cp) {
    unsigned c = s[0];
    size_t k;
    uint32_t v;
    if (c < 0x80) { *cp = c; return 1; }
    if ((c & 0xE0) == 0xC0) { k = 1; v = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { k = 2; v = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { k = 3; v = c & 0x07; }
    else { *cp = c; return 1; }
    if (k >= n) { *cp = c; return 1; }
    for (size_t j = 1; j <= k; ++j) {
        if ((s[j] & 0xC0) != 0x80) { *cp = c; return 1; }
        v = (v << 6) | (s[j] & 0x3F);
    }
    if ((k == 1 && v < 0x80) || (k == 2 && v < 0x800) || (k == 3 && v < 0x10000)) { *cp = c; return 1; }
    *cp = v;
    return k + 1;
}

/* "Latin-1" text (ID3v2 encoding 0, ID3v1) that is valid UTF-8 with at least
 * one multi-byte sequence is UTF-8: many taggers write it there, and real
 * Latin-1 text practically never forms valid UTF-8. Returns the length to
 * decode (a sequence cut by the field end, as in ID3v1's 30 bytes, is
 * dropped), or 0 to keep Latin-1. GBK / Shift-JIS / EUC-KR stay Latin-1. */
static size_t sniff_utf8(const unsigned char *p, size_t n) {
    size_t i = 0;
    int multi = 0;
    while (i < n && p[i]) {
        uint32_t cp;
        if (p[i] < 0x80) { i++; continue; }
        size_t k = utf8_dec(p + i, n - i, &cp);
        if (k == 1) {   /* invalid, unless a lead byte + continuations cut by the field end */
            size_t want = (p[i] & 0xE0) == 0xC0 ? 2 : (p[i] & 0xF0) == 0xE0 ? 3 : (p[i] & 0xF8) == 0xF0 ? 4 : 0;
            size_t j = i + 1;
            while (j < n && (p[j] & 0xC0) == 0x80) j++;
            return (want && j == n && n - i < want && multi) ? i : 0;
        }
        multi = 1;
        i += k;
    }
    return multi ? i : 0;
}

/* Decodes one NUL-terminated value of ID3 encoding `enc`; returns bytes used
 * (terminator included). *le carries UTF-16 byte order between values. */
static size_t dec_value(int enc, const unsigned char *p, size_t n, int *le, mt_out_t *o) {
    size_t i = 0, u8 = enc == 0 ? sniff_utf8(p, n) : 0;
    if (u8) {
        while (i < u8) { uint32_t cp; i += utf8_dec(p + i, u8 - i, &cp); out_cp(o, cp); }
        while (i < n && p[i]) i++;
        return i < n ? i + 1 : n;
    }
    if (enc == 1 || enc == 2) {
        if (enc == 2) *le = 0;
        while (i + 1 < n) {
            uint32_t u = *le ? (uint32_t)(p[i] | (p[i + 1] << 8)) : (uint32_t)((p[i] << 8) | p[i + 1]);
            i += 2;
            if (u == 0) return i;
            if (enc == 1 && u == 0xFEFF) continue;
            if (enc == 1 && u == 0xFFFE) { *le = !*le; continue; }
            if (u >= 0xD800 && u < 0xDC00 && i + 1 < n) {
                uint32_t lo = *le ? (uint32_t)(p[i] | (p[i + 1] << 8)) : (uint32_t)((p[i] << 8) | p[i + 1]);
                if (lo >= 0xDC00 && lo < 0xE000) { i += 2; u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00); }
            }
            out_cp(o, u);
        }
        return n;
    }
    while (i < n && p[i]) {
        uint32_t cp;
        if (enc == 3) i += utf8_dec(p + i, n - i, &cp);
        else cp = p[i++];
        out_cp(o, cp);
    }
    return i < n ? i + 1 : n;
}

void mt_put_utf8(char *dst, size_t cap, const unsigned char *s, size_t n) {
    if (!cap || dst[0]) return;
    mt_out_t o = {dst, cap, 0, 0};
    int le = 1;
    dec_value(3, s, n, &le, &o);
    out_end(&o);
}

void mt_put_latin1(char *dst, size_t cap, const unsigned char *s, size_t n) {
    if (!cap || dst[0]) return;
    mt_out_t o = {dst, cap, 0, 0};
    int le = 1;
    dec_value(0, s, n, &le, &o);
    out_end(&o);
}

/* ID3 text frame body (encoding byte + values); several values join with ", ". */
static void id3_text(const unsigned char *p, size_t n, char *dst, size_t cap) {
    if (!cap || dst[0] || n < 2) return;
    int enc = p[0], le = 1;
    if (enc > 3) return;
    mt_out_t o = {dst, cap, 0, 0};
    for (size_t i = 1, k = 0; i < n && !o.full && k < 16; ++k) {
        size_t before = o.len;
        if (k > 0) { out_cp(&o, ','); out_cp(&o, ' '); }
        size_t mark = o.len;
        i += dec_value(enc, p + i, n - i, &le, &o);
        if (o.len == mark) o.len = before;   /* empty value: drop the separator */
    }
    out_end(&o);
}

/* ---- ReplayGain ---------------------------------------------------------- */

/* "-6.48 dB" / "+0.5" / "0.988" -> value * scale, rounded; 0 = no number. */
static int scaled_num(const char *s, long scale, long *out) {
    while (*s == ' ') s++;
    int neg = (*s == '-');
    if (*s == '-' || *s == '+') s++;
    long ip = 0, fp = 0, fd = 1;
    int digits = 0;
    for (; *s >= '0' && *s <= '9' && digits < 6; ++s, ++digits) ip = ip * 10 + (*s - '0');
    if (*s == '.' || *s == ',') for (++s; *s >= '0' && *s <= '9'; ++s) if (fd < 1000000) { fp = fp * 10 + (*s - '0'); fd *= 10; digits++; }
    if (!digits) return 0;
    long v = ip * scale + (fp * scale + fd / 2) / fd;
    *out = neg ? -v : v;
    return 1;
}

static int key_eq(const unsigned char *k, size_t kn, const char *name) {
    size_t n = strlen(name);
    if (kn != n) return 0;
    for (size_t i = 0; i < n; ++i) {
        unsigned char c = k[i];
        if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 32);
        if (c != (unsigned char)name[i]) return 0;
    }
    return 1;
}

void mt_rg_field(mtag_t *t, const unsigned char *key, size_t kn, const char *val) {
    long v = 0;
    if (kn < 14 || (key[0] != 'R' && key[0] != 'r')) return;   /* cheap reject: every key starts with R */
    if (key_eq(key, kn, "REPLAYGAIN_TRACK_GAIN") && !(t->rg_flags & MTAG_RG_TRACK) && scaled_num(val, 100, &v)) {
        if (v > -6000 && v < 6000) { t->rg_track_cdb = (int)v; t->rg_flags |= MTAG_RG_TRACK; }
    } else if (key_eq(key, kn, "REPLAYGAIN_ALBUM_GAIN") && !(t->rg_flags & MTAG_RG_ALBUM) && scaled_num(val, 100, &v)) {
        if (v > -6000 && v < 6000) { t->rg_album_cdb = (int)v; t->rg_flags |= MTAG_RG_ALBUM; }
    } else if (key_eq(key, kn, "REPLAYGAIN_TRACK_PEAK") && !(t->rg_flags & MTAG_RG_TPEAK) && scaled_num(val, 100000, &v)) {
        if (v > 0 && v < 10000000) { t->rg_track_pk = (int)v; t->rg_flags |= MTAG_RG_TPEAK; }
    } else if (key_eq(key, kn, "REPLAYGAIN_ALBUM_PEAK") && !(t->rg_flags & MTAG_RG_APEAK) && scaled_num(val, 100000, &v)) {
        if (v > 0 && v < 10000000) { t->rg_album_pk = (int)v; t->rg_flags |= MTAG_RG_APEAK; }
    } else if (key_eq(key, kn, "R128_TRACK_GAIN") || key_eq(key, kn, "R128_ALBUM_GAIN")) {
        /* Q7.8 dB relative to -23 LUFS (RFC 7845); ReplayGain references -18 LUFS: +5 dB. */
        int album = key[5] == 'A' || key[5] == 'a', bit = album ? MTAG_RG_ALBUM : MTAG_RG_TRACK;
        if ((t->rg_flags & bit) || !scaled_num(val, 1, &v) || v < -32768 || v > 32767) return;
        int cdb = (int)((v * 100) / 256) + 500;
        if (album) t->rg_album_cdb = cdb; else t->rg_track_cdb = cdb;
        t->rg_flags |= bit;
    }
}

int mt_num(const char *s) {
    while (*s == ' ') s++;
    long v = 0;
    for (int d = 0; *s >= '0' && *s <= '9' && d < 9; ++s, ++d) v = v * 10 + (*s - '0');
    return (int)v;
}

void mt_num_field(int *dst, const char *s, int max) {
    if (*dst) return;
    int v = mt_num(s);
    *dst = (v < 0 || v > max) ? 0 : v;
}

int mt_pic_want(const mt_pic_t *pic, int type) {
    return pic && !pic->done && (pic->type < 0 || (type == 3 && pic->type != 3));
}

void mt_pic_take(mt_pic_t *pic, unsigned char *data, size_t len, int type) {
    free(pic->data);
    pic->data = data;
    pic->len = len;
    pic->type = type;
    if (type == 3) pic->done = 1;
}

/* ---- ID3v2 --------------------------------------------------------------- */

enum { F_NONE = 0, F_TITLE, F_ARTIST, F_ALBUM, F_AARTIST, F_TRACK, F_DISC, F_YEAR, F_PIC, F_TXXX, F_GENRE };

static int frame_kind(const unsigned char *id, int ver) {
    static const char *const v2[] = {"TT2", "TP1", "TAL", "TP2", "TRK", "TPA", "TYE", "PIC"};
    static const char *const v3[] = {"TIT2", "TPE1", "TALB", "TPE2", "TRCK", "TPOS", "TYER", "APIC"};
    for (int i = 0; i < 8; ++i)
        if (memcmp(id, ver == 2 ? v2[i] : v3[i], ver == 2 ? 3 : 4) == 0) return i + 1;
    if (ver == 4 && memcmp(id, "TDRC", 4) == 0) return F_YEAR;
    if (memcmp(id, ver == 2 ? "TXX" : "TXXX", ver == 2 ? 3 : 4) == 0) return F_TXXX;
    if (memcmp(id, ver == 2 ? "TCO" : "TCON", ver == 2 ? 3 : 4) == 0) return F_GENRE;
    return F_NONE;
}

static int id_ok(const unsigned char *h, int n) {
    for (int i = 0; i < n; ++i)
        if (!((h[i] >= 'A' && h[i] <= 'Z') || (h[i] >= '0' && h[i] <= '9'))) return 0;
    return 1;
}

static uint32_t syncsafe(const unsigned char *p) {
    return ((uint32_t)(p[0] & 0x7F) << 21) | ((uint32_t)(p[1] & 0x7F) << 14) | ((uint32_t)(p[2] & 0x7F) << 7) | (p[3] & 0x7F);
}

static size_t deunsync(unsigned char *p, size_t n) {
    size_t o = 0;
    for (size_t i = 0; i < n; ++i) {
        p[o++] = p[i];
        if (p[i] == 0xFF && i + 1 < n && p[i + 1] == 0x00) i++;
    }
    return o;
}

/* A frame header (or padding, or the tag end) starts at off. */
static int frame_at(mt_rd_t *rd, int64_t off, int64_t end) {
    if (off == end) return 1;
    if (off > end) return 0;
    if (off + 10 > end) {                               /* a few bytes of padding before the end */
        const unsigned char *z = mt_get(rd, off, (size_t)(end - off));
        for (int64_t i = 0; z && i < end - off; ++i) if (z[i]) return 0;
        return z != NULL;
    }
    const unsigned char *h = mt_get(rd, off, 10);
    return h && (h[0] == 0 || id_ok(h, 4));
}

/* v2.4 sizes are syncsafe, but some writers stored plain integers: take the
 * reading after which the next frame header lines up. */
static uint32_t v24_size(mt_rd_t *rd, int64_t pos, int64_t end, const unsigned char *raw4) {
    uint32_t plain = mt_be32(raw4), ss = syncsafe(raw4);
    if ((raw4[0] | raw4[1] | raw4[2] | raw4[3]) & 0x80) return plain;
    if (plain == ss || frame_at(rd, pos + 10 + ss, end)) return ss;
    return frame_at(rd, pos + 10 + plain, end) ? plain : ss;
}

/* Offset of the image data inside an APIC (or v2.2 PIC) body; -1 = malformed. */
static long apic_head(const unsigned char *b, size_t n, int v22, int *type) {
    if (n < 4) return -1;
    int enc = b[0];
    size_t i = 1;
    if (v22) i = 4;
    else { while (i < n && b[i]) i++; i++; }
    if (i >= n) return -1;
    *type = b[i++];
    if (enc == 1 || enc == 2) { while (i + 1 < n && (b[i] || b[i + 1])) i += 2; i += 2; }
    else { while (i < n && b[i]) i++; i++; }
    return i < n ? (long)i : -1;
}

static void id3_picture(mt_rd_t *rd, int64_t body, size_t fs, int v22, int unsync, mt_pic_t *pic) {
    int type = 0;
    if (unsync) {   /* the payload must be de-unsynchronised as a whole */
        if (fs > pic->max + 4096) return;
        unsigned char *b = malloc(fs ? fs : 1);
        if (!b || mt_read_into(rd, body, b, fs) != 0) { free(b); return; }
        size_t n = deunsync(b, fs);
        long h = apic_head(b, n, v22, &type);
        if (h > 0 && mt_pic_want(pic, type)) { memmove(b, b + h, n - (size_t)h); mt_pic_take(pic, b, n - (size_t)h, type); }
        else free(b);
        return;
    }
    unsigned char hb[1024];
    size_t hn = fs < sizeof(hb) ? fs : sizeof(hb);
    const unsigned char *hp = mt_get(rd, body, hn);
    if (!hp) return;
    memcpy(hb, hp, hn);
    long h = apic_head(hb, hn, v22, &type);
    if (h <= 0 || !mt_pic_want(pic, type) || fs - (size_t)h > pic->max) return;
    size_t dn = fs - (size_t)h;
    unsigned char *b = malloc(dn);
    if (b && mt_read_into(rd, body + h, b, dn) == 0) mt_pic_take(pic, b, dn, type);
    else free(b);
}

static void id3_frame(mt_rd_t *rd, int ver, int kind, int64_t body, size_t fs, int fl, int tag_unsync,
                      mtag_t *t, mt_pic_t *pic) {
    int unsync = 0;
    if (ver == 3) {
        if (fl & 0x00C0) return;                        /* compressed / encrypted */
        if (fl & 0x0020) { if (fs < 1) return; body++; fs--; }   /* grouping id */
    } else if (ver == 4) {
        if (fl & 0x000C) return;
        if (fl & 0x0040) { if (fs < 1) return; body++; fs--; }
        if (fl & 0x0001) { if (fs < 4) return; body += 4; fs -= 4; }   /* data length indicator */
        unsync = (fl & 0x0002) || tag_unsync;
    }
    if (kind == F_PIC) { if (pic && !pic->done) id3_picture(rd, body, fs, ver == 2, unsync, pic); return; }
    unsigned char tb[TEXT_MAX];
    size_t n = fs < sizeof(tb) ? fs : sizeof(tb);
    const unsigned char *p = mt_get(rd, body, n);
    if (!p || n < 2) return;
    memcpy(tb, p, n);
    if (unsync) n = deunsync(tb, n);
    char num[32] = "";
    switch (kind) {
    case F_TITLE:   id3_text(tb, n, t->title, sizeof(t->title)); break;
    case F_ARTIST:  id3_text(tb, n, t->artist, sizeof(t->artist)); break;
    case F_ALBUM:   id3_text(tb, n, t->album, sizeof(t->album)); break;
    case F_AARTIST: id3_text(tb, n, t->albumartist, sizeof(t->albumartist)); break;
    case F_TRACK:   id3_text(tb, n, num, sizeof(num)); mt_num_field(&t->track, num, 9999); break;
    case F_DISC:    id3_text(tb, n, num, sizeof(num)); mt_num_field(&t->disc, num, 999); break;
    case F_YEAR:    id3_text(tb, n, num, sizeof(num)); mt_num_field(&t->year, num, 9999); break;
    case F_GENRE:   id3_text(tb, n, t->genre, sizeof(t->genre)); break;   /* "(17)" / "17": musicd's info maps it */
    case F_TXXX: {                                      /* description, value: ReplayGain only */
        if (tb[0] > 3) break;
        char desc[48], val[48];
        int le = 1;
        mt_out_t d = {desc, sizeof(desc), 0, 0}, v = {val, sizeof(val), 0, 0};
        size_t used = 1 + dec_value(tb[0], tb + 1, n - 1, &le, &d);
        out_end(&d);
        if (used >= n) break;
        dec_value(tb[0], tb + used, n - used, &le, &v);
        out_end(&v);
        mt_rg_field(t, (const unsigned char *)desc, strlen(desc), val);
        break;
    }
    default: break;
    }
}

static void id3_frames(mt_rd_t *rd, int ver, int64_t pos, int64_t end, int tag_unsync, mtag_t *t, mt_pic_t *pic) {
    int hl = ver == 2 ? 6 : 10;
    for (int k = 0; k < 2048 && pos + hl <= end; ++k) {
        const unsigned char *hp = mt_get(rd, pos, (size_t)hl);
        if (!hp || hp[0] == 0) break;                   /* padding */
        unsigned char h[10];
        memcpy(h, hp, (size_t)hl);
        if (!id_ok(h, ver == 2 ? 3 : 4)) break;
        uint32_t fs;
        int fl = 0;
        if (ver == 2) fs = mt_be24(h + 3);
        else if (ver == 3) { fs = mt_be32(h + 4); fl = (h[8] << 8) | h[9]; }
        else { fs = v24_size(rd, pos, end, h + 4); fl = (h[8] << 8) | h[9]; }
        int64_t body = pos + hl, next = body + (int64_t)fs;
        if (next > end) next = end;                     /* truncated frame: keep what is there */
        int kind = frame_kind(h, ver);
        if (kind != F_NONE && next > body) id3_frame(rd, ver, kind, body, (size_t)(next - body), fl, tag_unsync, t, pic);
        if (MT_PIC_FINISHED(pic)) break;
        pos = next;
    }
}

int mt_id3v2(mt_rd_t *rd, int64_t off, mtag_t *t, mt_pic_t *pic, int64_t *tag_end) {
    const unsigned char *hp = mt_get(rd, off, 10);
    if (!hp || memcmp(hp, "ID3", 3) != 0 || ((hp[6] | hp[7] | hp[8] | hp[9]) & 0x80)) return 0;
    unsigned char h[10];
    memcpy(h, hp, 10);
    int ver = h[3], flags = h[5];
    int64_t end = off + 10 + (int64_t)syncsafe(h + 6);
    *tag_end = end + ((ver == 4 && (flags & 0x10)) ? 10 : 0);
    if (ver < 2 || ver > 4 || (ver == 2 && (flags & 0x40))) return 1;   /* unknown / v2.2 compressed */
    if (end > rd->size) end = rd->size;
    int64_t pos = off + 10;
    if (ver >= 3 && (flags & 0x40)) {                   /* extended header */
        const unsigned char *e = mt_get(rd, pos, 4);
        if (!e) return 1;
        if (ver == 3) pos += 4 + (int64_t)mt_be32(e);
        else { uint32_t es = syncsafe(e); if (es < 6) return 1; pos += es; }
    }
    if (pos >= end) return 1;
    if (!(flags & 0x80) || ver == 4) { id3_frames(rd, ver, pos, end, flags & 0x80, t, pic); return 1; }
    /* v2.2/2.3 whole-tag unsynchronisation: frame sizes count the decoded bytes. */
    size_t want = (size_t)(end - pos), cap = pic ? pic->max + 65536 : TAG_MEM_CAP;
    if (want > cap) want = cap;
    unsigned char *b = malloc(want ? want : 1);
    if (!b || mt_read_into(rd, pos, b, want) != 0) { free(b); return 1; }
    mt_rd_t m = {-1, 0, b, 0, 0, 0, 0, 1};
    m.size = (int64_t)deunsync(b, want);
    m.cap = m.blen = (size_t)m.size;
    id3_frames(&m, ver, 0, m.size, 0, t, pic);
    free(b);
    return 1;
}

/* ---- ID3v1, MP3 duration ------------------------------------------------- */

static int id3v1(mt_rd_t *rd, mtag_t *t) {
    unsigned char v[128];
    if (rd->size < 128 || mt_read_into(rd, rd->size - 128, v, 128) != 0 || memcmp(v, "TAG", 3) != 0) return 0;
    mt_put_latin1(t->title, sizeof(t->title), v + 3, 30);
    mt_put_latin1(t->artist, sizeof(t->artist), v + 33, 30);
    mt_put_latin1(t->album, sizeof(t->album), v + 63, 30);
    char y[5] = {(char)v[93], (char)v[94], (char)v[95], (char)v[96], 0};
    mt_num_field(&t->year, y, 9999);
    if (v[125] == 0 && v[126] != 0 && !t->track) t->track = v[126];   /* ID3v1.1 */
    return 1;
}

static int l3_frame(const unsigned char *b, int *sr, int *br, int *mpeg1, int *mono, int *len) {
    static const int br1[15] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320};
    static const int br2[15] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160};
    static const int srt[3] = {44100, 48000, 32000};
    if (b[0] != 0xFF || (b[1] & 0xE0) != 0xE0) return 0;
    int ver = (b[1] >> 3) & 3, layer = (b[1] >> 1) & 3, bi = b[2] >> 4, si = (b[2] >> 2) & 3;
    if (ver == 1 || layer != 1 || bi == 0 || bi == 15 || si == 3) return 0;
    *mpeg1 = ver == 3;
    *sr = srt[si] >> (ver == 3 ? 0 : ver == 2 ? 1 : 2);
    *br = *mpeg1 ? br1[bi] : br2[bi];
    *mono = ((b[3] >> 6) & 3) == 3;
    *len = (*mpeg1 ? 144 : 72) * *br * 1000 / *sr + ((b[2] >> 1) & 1);
    return 1;
}

static int mp3_dur(mt_rd_t *rd, int64_t start, int has_v1, mtag_t *t) {
    int64_t avail = rd->size - start;
    size_t n = avail < 4096 ? (size_t)(avail > 0 ? avail : 0) : 4096;
    if (n < 4) return 0;
    const unsigned char *b = mt_get(rd, start, n);
    if (!b) return 0;
    int sr = 0, br = 0, m1 = 0, mono = 0, len = 0;
    size_t i = 0;
    for (; i + 4 <= n; ++i) {
        if (!l3_frame(b + i, &sr, &br, &m1, &mono, &len)) continue;
        int s2, b2, m2, o2, l2;
        if (i + (size_t)len + 4 > n || l3_frame(b + i + len, &s2, &b2, &m2, &o2, &l2)) break;   /* next frame agrees */
    }
    if (i + 4 > n) return 0;
    int64_t fpos = start + (int64_t)i;
    snprintf(t->codec, sizeof(t->codec), "mp3");
    t->rate = sr;
    t->channels = mono ? 1 : 2;
    t->kbps = br;   /* cleared below for VBR (Xing / VBRI): the average is worked out instead */
    int spf = m1 ? 1152 : 576, xoff = 4 + (m1 ? (mono ? 17 : 32) : (mono ? 9 : 17));
    const unsigned char *x = mt_get(rd, fpos, 64);
    if (x && (memcmp(x + xoff, "Xing", 4) == 0 || memcmp(x + xoff, "Info", 4) == 0) && (mt_be32(x + xoff + 4) & 1)) {
        uint32_t frames = mt_be32(x + xoff + 8);
        if (memcmp(x + xoff, "Xing", 4) == 0) t->kbps = 0;
        return (int)((uint64_t)frames * (uint64_t)spf / (uint64_t)sr);
    }
    if (x && memcmp(x + 36, "VBRI", 4) == 0) t->kbps = 0;
    if (x && memcmp(x + 36, "VBRI", 4) == 0) return (int)((uint64_t)mt_be32(x + 36 + 14) * (uint64_t)spf / (uint64_t)sr);
    int64_t bytes = rd->size - fpos - (has_v1 ? 128 : 0);
    return bytes > 0 ? (int)(bytes * 8 / ((int64_t)br * 1000)) : 0;
}

/* ---- entry points -------------------------------------------------------- */

static void parse(mt_rd_t *rd, mtag_t *t, mt_pic_t *pic) {
    int want_dur = pic == NULL;
    const unsigned char *s = mt_get(rd, 0, 12);
    unsigned char sig[12] = {0};
    if (s) memcpy(sig, s, 12);
    int64_t end = 0;
    if (s && mt_id3v2(rd, 0, t, pic, &end)) {
        const unsigned char *f = mt_get(rd, end, 4);
        if (f && memcmp(f, "fLaC", 4) == 0) { mt_flac(rd, end, t, pic, want_dur); return; }
    } else if (s && memcmp(sig, "fLaC", 4) == 0) { mt_flac(rd, 0, t, pic, want_dur); return; }
    else if (s && memcmp(sig, "OggS", 4) == 0) { mt_ogg(rd, t, pic, want_dur); return; }
    else if (s && memcmp(sig, "RIFF", 4) == 0 && memcmp(sig + 8, "WAVE", 4) == 0) { if (!pic) mt_wav(rd, t); return; }
    if (pic) return;
    int v1 = id3v1(rd, t);
    t->dur_sec = mp3_dur(rd, end, v1, t);
}

static int rd_open(mt_rd_t *rd, const char *path, int64_t budget) {
    memset(rd, 0, sizeof(*rd));
    rd->fd = open(path, O_RDONLY | O_CLOEXEC);
    if (rd->fd < 0) return -1;
    struct stat st;
    if (fstat(rd->fd, &st) != 0 || !S_ISREG(st.st_mode) || !(rd->buf = malloc(MT_WIN))) {
        close(rd->fd);
        return -1;
    }
    rd->size = (int64_t)st.st_size;
    rd->cap = MT_WIN;
    rd->budget = budget;
#ifdef POSIX_FADV_RANDOM
    posix_fadvise(rd->fd, 0, 0, POSIX_FADV_RANDOM);   /* no readahead: a scan reads ~3 small pieces per file */
#endif
    return 0;
}

static void rd_close(mt_rd_t *rd) { free(rd->buf); close(rd->fd); }

int mtag_read(const char *path, mtag_t *out) {
    memset(out, 0, sizeof(*out));
    mt_rd_t rd;
    if (rd_open(&rd, path, TAG_BUDGET) != 0) return -1;
    parse(&rd, out, NULL);
    if (out->dur_sec < 0 || out->dur_sec > 360000) out->dur_sec = 0;
    rd_close(&rd);
    return 0;
}

unsigned char *mtag_picture(const char *path, size_t max_bytes, size_t *out_len) {
    *out_len = 0;
    mt_rd_t rd;
    if (rd_open(&rd, path, (int64_t)max_bytes * 2 + (1 << 20)) != 0) return NULL;
    mtag_t scratch;
    memset(&scratch, 0, sizeof(scratch));
    mt_pic_t pic = {NULL, 0, -1, max_bytes, 0};
    parse(&rd, &scratch, &pic);
    rd_close(&rd);
    if (pic.data && pic.len == 0) { free(pic.data); pic.data = NULL; }
    *out_len = pic.data ? pic.len : 0;
    return pic.data;
}
