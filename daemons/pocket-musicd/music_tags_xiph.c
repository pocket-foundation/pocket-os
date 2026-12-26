/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* FLAC metadata blocks, Ogg Vorbis / Opus comment headers, Vorbis comments
 * (+ METADATA_BLOCK_PICTURE) and WAV LIST/INFO for music_tags.c. */
#include "music_tags_priv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COMMENT_CAP (128 * 1024)   /* text scan: bytes of one comment block / packet kept */

static int key_is(const unsigned char *k, size_t kn, const char *name) {
    size_t n = strlen(name);
    if (kn != n) return 0;
    for (size_t i = 0; i < n; ++i) {
        unsigned char c = k[i];
        if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 32);
        if (c != (unsigned char)name[i]) return 0;
    }
    return 1;
}

static void num_from(int *dst, const unsigned char *v, size_t n, int max) {
    char b[32];
    if (n >= sizeof(b)) n = sizeof(b) - 1;
    memcpy(b, v, n);
    b[n] = '\0';
    mt_num_field(dst, b, max);
}

/* FLAC PICTURE block body: offset of the image data, its length and type; -1 = malformed. */
static long flac_pic(const unsigned char *b, size_t n, size_t *dlen, int *type) {
    if (n < 32) return -1;
    uint32_t ty = mt_be32(b);
    *type = ty > 20 ? 0 : (int)ty;
    size_t i = 4;
    uint32_t ml = mt_be32(b + i);
    i += 4;
    if (ml > n - i) return -1;
    i += ml;
    if (n - i < 4) return -1;
    uint32_t dl = mt_be32(b + i);
    i += 4;
    if (dl > n - i) return -1;
    i += dl;
    if (n - i < 20) return -1;
    i += 16;                                     /* width, height, depth, colours */
    uint32_t len = mt_be32(b + i);
    i += 4;
    if (len == 0 || len > n - i) return -1;
    *dlen = len;
    return (long)i;
}

/* Takes ownership of b (a whole PICTURE body) for the picture search, or frees it. */
static void offer_block(mt_pic_t *pic, unsigned char *b, size_t n) {
    size_t dl = 0;
    int ty = 0;
    long d = flac_pic(b, n, &dl, &ty);
    if (d < 0 || dl > pic->max || !mt_pic_want(pic, ty)) { free(b); return; }
    memmove(b, b + d, dl);
    mt_pic_take(pic, b, dl, ty);
}

static int b64v(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static void b64_picture(const unsigned char *v, size_t n, mt_pic_t *pic) {
    if (n / 4 * 3 > pic->max + 65536) return;
    unsigned char *b = malloc(n / 4 * 3 + 3);
    if (!b) return;
    size_t o = 0;
    unsigned acc = 0;
    int bits = 0;
    for (size_t i = 0; i < n; ++i) {
        int d = b64v(v[i]);
        if (d < 0) { if (v[i] == '=') break; continue; }
        acc = (acc << 6) | (unsigned)d;
        bits += 6;
        if (bits >= 8) { bits -= 8; b[o++] = (unsigned char)(acc >> bits); acc &= (1u << bits) - 1; }
    }
    offer_block(pic, b, o);
}

void mt_vorbis_comment(const unsigned char *p, size_t n, mtag_t *t, mt_pic_t *pic) {
    if (n < 8) return;
    uint32_t vl = mt_le32(p);
    if (vl > n - 8) return;
    size_t i = 4 + vl;
    uint32_t cnt = mt_le32(p + i);
    i += 4;
    for (uint32_t k = 0; k < cnt && k < 4096 && n - i >= 4; ++k) {
        uint32_t len = mt_le32(p + i);
        i += 4;
        if (len > n - i) break;                      /* truncated packet: keep what we have */
        const unsigned char *e = p + i, *eq = memchr(e, '=', len);
        i += len;
        if (!eq) continue;
        size_t kn = (size_t)(eq - e), vn = len - kn - 1;
        const unsigned char *v = eq + 1;
        if (key_is(e, kn, "TITLE")) mt_put_utf8(t->title, sizeof(t->title), v, vn);
        else if (key_is(e, kn, "ARTIST")) mt_put_utf8(t->artist, sizeof(t->artist), v, vn);
        else if (key_is(e, kn, "ALBUM")) mt_put_utf8(t->album, sizeof(t->album), v, vn);
        else if (key_is(e, kn, "ALBUMARTIST") || key_is(e, kn, "ALBUM ARTIST") || key_is(e, kn, "ALBUM_ARTIST"))
            mt_put_utf8(t->albumartist, sizeof(t->albumartist), v, vn);
        else if (key_is(e, kn, "TRACKNUMBER")) num_from(&t->track, v, vn, 9999);
        else if (key_is(e, kn, "DISCNUMBER")) num_from(&t->disc, v, vn, 999);
        else if (key_is(e, kn, "DATE") || key_is(e, kn, "YEAR")) num_from(&t->year, v, vn, 9999);
        else if (key_is(e, kn, "GENRE")) mt_put_utf8(t->genre, sizeof(t->genre), v, vn);
        else if (pic && key_is(e, kn, "METADATA_BLOCK_PICTURE") && !pic->done) b64_picture(v, vn, pic);
        else if (kn >= 14 && (e[0] == 'R' || e[0] == 'r')) {   /* REPLAYGAIN_* / R128_* */
            char val[48];
            size_t n2 = vn < sizeof(val) - 1 ? vn : sizeof(val) - 1;
            memcpy(val, v, n2);
            val[n2] = '\0';
            mt_rg_field(t, e, kn, val);
        }
    }
}

int mt_flac(mt_rd_t *rd, int64_t off, mtag_t *t, mt_pic_t *pic, int want_dur) {
    const unsigned char *s = mt_get(rd, off, 4);
    if (!s || memcmp(s, "fLaC", 4) != 0) return 0;
    int64_t pos = off + 4;
    for (int k = 0; k < 256; ++k) {
        const unsigned char *hp = mt_get(rd, pos, 4);
        if (!hp) break;
        int last = hp[0] & 0x80, type = hp[0] & 0x7F;
        uint32_t len = mt_be24(hp + 1);
        int64_t body = pos + 4;
        if (type == 127) break;                      /* invalid block type */
        if (type == 0 && want_dur && len >= 18) {    /* STREAMINFO */
            const unsigned char *si = mt_get(rd, body, 18);
            if (si) {
                uint32_t rate = ((uint32_t)si[10] << 12) | ((uint32_t)si[11] << 4) | (si[12] >> 4);
                uint64_t total = ((uint64_t)(si[13] & 0x0F) << 32) | mt_be32(si + 14);
                if (rate) t->dur_sec = (int)(total / rate);
                snprintf(t->codec, sizeof(t->codec), "flac");
                t->rate = (int)rate;
                t->channels = ((si[12] >> 1) & 7) + 1;
                t->bits = (((si[12] & 1) << 4) | (si[13] >> 4)) + 1;
            }
        } else if (type == 4 && len > 0) {           /* VORBIS_COMMENT */
            size_t cap = pic ? pic->max / 3 * 4 + 65536 : COMMENT_CAP, n = len < cap ? len : cap;
            unsigned char *b = malloc(n);
            if (b && mt_read_into(rd, body, b, n) == 0) mt_vorbis_comment(b, n, t, pic);
            free(b);
        } else if (type == 6 && pic && !pic->done && len >= 32 && len <= pic->max + 65536) {   /* PICTURE */
            const unsigned char *tp = mt_get(rd, body, 4);
            uint32_t ty = tp ? mt_be32(tp) : 0;
            if (tp && mt_pic_want(pic, ty > 20 ? 0 : (int)ty)) {
                unsigned char *b = malloc(len);
                if (b && mt_read_into(rd, body, b, len) == 0) offer_block(pic, b, len);
                else free(b);
            }
        }
        if (last || MT_PIC_FINISHED(pic)) break;
        pos = body + (int64_t)len;
    }
    return 1;
}

static void ogg_tail(mt_rd_t *rd, uint32_t serial, long rate, int preskip, mtag_t *t) {
    size_t tn = rd->size < 65536 ? (size_t)rd->size : 65536;
    unsigned char *b = tn >= 27 ? malloc(tn) : NULL;
    if (b && mt_read_into(rd, rd->size - (int64_t)tn, b, tn) == 0) {
        for (size_t i = tn - 27 + 1; i-- > 0;) {
            if (memcmp(b + i, "OggS", 4) != 0 || b[i + 4] != 0 || mt_le32(b + i + 14) != serial) continue;
            int64_t g = (int64_t)mt_le64(b + i + 6);
            if (g < 0) continue;                    /* -1: no packet ends on this page */
            if (g > preskip) t->dur_sec = (int)((g - preskip) / rate);
            break;
        }
    }
    free(b);
}

int mt_ogg(mt_rd_t *rd, mtag_t *t, mt_pic_t *pic, int want_dur) {
    size_t cap = pic ? pic->max / 3 * 4 + 65536 : COMMENT_CAP, plen = 0, pcap = 0;
    unsigned char *pk = NULL;
    uint32_t serial = 0;
    long rate = 0;
    int pkt = 0, stop = 0, preskip = 0, over = 0;
    int64_t pos = 0;
    for (int pg = 0; pg < 1024 && !stop; ++pg) {
        const unsigned char *h = mt_get(rd, pos, 27);
        if (!h || memcmp(h, "OggS", 4) != 0 || h[4] != 0) break;
        uint32_t ser = mt_le32(h + 14);
        int nseg = h[26];
        if (pg == 0) serial = ser;
        unsigned char lace[255];
        const unsigned char *sg = mt_get(rd, pos + 27, (size_t)nseg);
        if (!sg && nseg) break;
        if (nseg) memcpy(lace, sg, (size_t)nseg);
        size_t blen = 0;
        for (int s = 0; s < nseg; ++s) blen += lace[s];
        int64_t body = pos + 27 + nseg;
        pos = body + (int64_t)blen;
        if (ser != serial) continue;                 /* another logical stream */
        const unsigned char *bd = blen ? mt_get(rd, body, blen) : NULL;
        if (blen && !bd) break;
        size_t o = 0;
        for (int s = 0; s < nseg && !stop; ++s) {
            size_t l = lace[s];
            if (plen + l > cap) over = 1;          /* keep the head of an oversized packet */
            if (!over && l) {
                if (plen + l > pcap) {
                    size_t nc = pcap ? pcap * 2 : 4096;
                    while (nc < plen + l) nc *= 2;
                    unsigned char *n = realloc(pk, nc);
                    if (!n) { stop = 1; break; }
                    pk = n;
                    pcap = nc;
                }
                memcpy(pk + plen, bd + o, l);
                plen += l;
            }
            o += l;
            if (l == 255) continue;                  /* packet continues */
            if (pkt == 0) {                          /* identification header */
                if (plen >= 24 && pk[0] == 1 && memcmp(pk + 1, "vorbis", 6) == 0) {
                    rate = (long)mt_le32(pk + 12);
                    snprintf(t->codec, sizeof(t->codec), "vorbis");
                    t->channels = pk[11];
                    t->rate = (int)rate;
                    int32_t nom = (int32_t)mt_le32(pk + 20);   /* bitrate_nominal, <= 0 = unset */
                    t->kbps = nom > 0 ? nom / 1000 : 0;
                } else if (plen >= 19 && memcmp(pk, "OpusHead", 8) == 0) {
                    rate = 48000;
                    preskip = pk[10] | (pk[11] << 8);
                    snprintf(t->codec, sizeof(t->codec), "opus");
                    t->channels = pk[9];
                    t->rate = (int)mt_le32(pk + 12);
                    if (t->rate <= 0) t->rate = 48000;
                }
                else stop = 1;
            } else {                                 /* comment header */
                if (plen >= 7 && pk[0] == 3 && memcmp(pk + 1, "vorbis", 6) == 0) mt_vorbis_comment(pk + 7, plen - 7, t, pic);
                else if (plen >= 8 && memcmp(pk, "OpusTags", 8) == 0) mt_vorbis_comment(pk + 8, plen - 8, t, pic);
                stop = 1;
            }
            pkt++;
            plen = 0;
            over = 0;
        }
    }
    free(pk);
    if (want_dur && rate > 0 && pkt > 0) ogg_tail(rd, serial, rate, preskip, t);
    return 1;
}

int mt_wav(mt_rd_t *rd, mtag_t *t) {
    int64_t pos = 12;
    uint32_t byterate = 0;
    int64_t data = 0;
    for (int k = 0; k < 64 && pos + 8 <= rd->size; ++k) {
        const unsigned char *h = mt_get(rd, pos, 8);
        if (!h) break;
        unsigned char id[4];
        memcpy(id, h, 4);
        uint32_t size = mt_le32(h + 4);
        int64_t body = pos + 8;
        if (memcmp(id, "fmt ", 4) == 0 && size >= 16) {
            const unsigned char *f = mt_get(rd, body, 16);
            if (f) {
                byterate = mt_le32(f + 8);
                snprintf(t->codec, sizeof(t->codec), "pcm");
                t->channels = f[2] | (f[3] << 8);
                t->rate = (int)mt_le32(f + 4);
                t->bits = f[14] | (f[15] << 8);
                t->kbps = (int)(byterate * 8 / 1000);
            }
        } else if (memcmp(id, "data", 4) == 0) {
            data = (int64_t)size > rd->size - body ? rd->size - body : (int64_t)size;
        } else if (memcmp(id, "LIST", 4) == 0 && size >= 4) {
            size_t n = size < 16384 ? size : 16384;
            const unsigned char *l = mt_get(rd, body, n);
            if (l && memcmp(l, "INFO", 4) == 0) {
                for (size_t i = 4; i + 8 <= n;) {
                    uint32_t sz = mt_le32(l + i + 4);
                    const unsigned char *v = l + i + 8;
                    size_t vn = sz < n - i - 8 ? sz : n - i - 8;
                    if (memcmp(l + i, "INAM", 4) == 0) mt_put_utf8(t->title, sizeof(t->title), v, vn);
                    else if (memcmp(l + i, "IART", 4) == 0) mt_put_utf8(t->artist, sizeof(t->artist), v, vn);
                    else if (memcmp(l + i, "IPRD", 4) == 0) mt_put_utf8(t->album, sizeof(t->album), v, vn);
                    else if (memcmp(l + i, "IGNR", 4) == 0) mt_put_utf8(t->genre, sizeof(t->genre), v, vn);
                    else if (memcmp(l + i, "ITRK", 4) == 0 || memcmp(l + i, "IPRT", 4) == 0) num_from(&t->track, v, vn, 9999);
                    if (sz > n - i - 8) break;
                    i += 8 + sz + (sz & 1);
                }
            }
        }
        pos = body + (int64_t)size + (size & 1);
    }
    if (byterate > 0 && data > 0) t->dur_sec = (int)(data / byterate);
    return 1;
}
