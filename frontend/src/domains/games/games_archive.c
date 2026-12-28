/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_archive.h"
#include "domains/games/games_m3u.h"

#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

static char g_dir[320], g_file[400];

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

static void fail(char *err, size_t cap, const char *msg) { if (err && cap) snprintf(err, cap, "%s", msg); }

int games_archive_core_keeps(const char *core_so) {
    static const char *const keep[] = {"fbneo_", "fbalpha", "mame", "neogeo", "geolith", "flycast"};
    if (!core_so) return 0;
    for (size_t i = 0; i < sizeof(keep) / sizeof(keep[0]); ++i)
        if (strncasecmp(core_so, keep[i], strlen(keep[i])) == 0) return 1;
    return 0;
}

int games_archive_is_archive(const char *p) {
    const char *dot = p ? strrchr(p, '.') : NULL;
    return dot && (strcasecmp(dot, ".zip") == 0 || strcasecmp(dot, ".7z") == 0);
}

static int ext_ok(const char *name, const char *exts) {
    const char *dot = strrchr(name, '.');
    if (!dot || !dot[1]) return 0;
    dot++;
    if (strcasecmp(dot, "zip") == 0 || strcasecmp(dot, "7z") == 0) return 0;
    if (!exts || !exts[0]) return 1;
    size_t n = strlen(dot);
    for (const char *p = exts; *p;) {
        const char *bar = strchr(p, '|');
        size_t len = bar ? (size_t)(bar - p) : strlen(p);
        if (len == n && strncasecmp(p, dot, n) == 0) return 1;
        if (!bar) break;
        p = bar + 1;
    }
    return 0;
}

static void rm_tree_files(const char *dir) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.') continue;
        char p[512]; snprintf(p, sizeof(p), "%.300s/%.150s", dir, e->d_name);
        struct stat st;
        if (lstat(p, &st) == 0 && S_ISDIR(st.st_mode)) { rm_tree_files(p); rmdir(p); } else unlink(p);
    }
    closedir(d);
}

void games_archive_cleanup(void) {
    games_m3u_cleanup();
    if (g_file[0]) unlink(g_file);
    if (g_dir[0]) rmdir(g_dir);
    g_file[0] = g_dir[0] = '\0';
}

/* Stream-inflate (or copy) one member to `out`; enforces the cap on real output, not the header. */
static int copy_member(FILE *in, long data_off, uint16_t method, uint32_t csize, uint32_t usize, uint32_t crc, FILE *out) {
    if (fseek(in, data_off, SEEK_SET) != 0) return -1;
    uint8_t ib[16384], ob[16384];
    uint32_t left = csize; uint64_t total = 0; uLong c = crc32(0L, Z_NULL, 0);
    z_stream zs; memset(&zs, 0, sizeof(zs));
    if (method == 8 && inflateInit2(&zs, -MAX_WBITS) != Z_OK) return -1;
    int rc = 0, zr = Z_OK;
    while (rc == 0 && (method == 0 ? left > 0 : zr != Z_STREAM_END)) {
        size_t want = left < sizeof(ib) ? left : sizeof(ib);
        size_t got = want ? fread(ib, 1, want, in) : 0;
        if (want && got == 0) { rc = -1; break; }
        left -= (uint32_t)got;
        if (method == 0) {
            total += got; c = crc32(c, ib, (uInt)got);
            if (total > usize || total > GAMES_ARCHIVE_MAX_BYTES || fwrite(ib, 1, got, out) != got) rc = -1;
            continue;
        }
        zs.next_in = ib; zs.avail_in = (uInt)got;
        do {
            zs.next_out = ob; zs.avail_out = sizeof(ob);
            zr = inflate(&zs, Z_NO_FLUSH);
            /* Z_BUF_ERROR: input used up exactly as `ob` filled; the next chunk goes on */
            if (zr != Z_OK && zr != Z_STREAM_END && zr != Z_BUF_ERROR) { rc = -1; break; }
            size_t n = sizeof(ob) - zs.avail_out;
            total += n; c = crc32(c, ob, (uInt)n);
            if (total > usize || total > GAMES_ARCHIVE_MAX_BYTES || fwrite(ob, 1, n, out) != n) { rc = -1; break; }
        } while (zs.avail_out == 0 && zr != Z_STREAM_END);
        if (zr != Z_STREAM_END && got == 0) rc = -1;
    }
    if (method == 8) inflateEnd(&zs);
    return (rc == 0 && total == usize && c == crc) ? 0 : -1;
}

typedef struct { FILE *in; long off; uint32_t csize, usize, crc; uint16_t method; char base[160]; } member_t;

/* The first file in the zip the emulator can use; m->in stays open at 0. */
static int find_member(const char *zip_path, const char *exts, member_t *m, char *err, size_t err_cap) {
    const char *dot = strrchr(zip_path, '.');
    if (dot && strcasecmp(dot, ".7z") == 0) { fail(err, err_cap, "7z not supported (use .zip)"); return -1; }
    FILE *in = fopen(zip_path, "rb");
    if (!in) { fail(err, err_cap, "Cannot open archive"); return -1; }
    fseek(in, 0, SEEK_END); long fsz = ftell(in);
    long tail = fsz < 65557 ? fsz : 65557;
    uint8_t *buf = fsz >= 22 ? malloc((size_t)tail) : NULL;
    if (!buf || fseek(in, fsz - tail, SEEK_SET) != 0 || fread(buf, 1, (size_t)tail, in) != (size_t)tail) { free(buf); fclose(in); fail(err, err_cap, "Not a zip file"); return -1; }
    long e = tail - 22;
    while (e >= 0 && rd32(buf + e) != 0x06054b50u) e--;
    if (e < 0) { free(buf); fclose(in); fail(err, err_cap, "Not a zip file"); return -1; }
    unsigned count = rd16(buf + e + 10); uint32_t cd_size = rd32(buf + e + 12), cd_off = rd32(buf + e + 16);
    free(buf);
    if (count == 0xFFFF || cd_off == 0xFFFFFFFFu || cd_size > 8u * 1024 * 1024 || (long)cd_off + (long)cd_size > fsz) { fclose(in); fail(err, err_cap, "Unsupported zip"); return -1; }
    uint8_t *cd = malloc(cd_size ? cd_size : 1);
    if (!cd || fseek(in, (long)cd_off, SEEK_SET) != 0 || fread(cd, 1, cd_size, in) != cd_size) { free(cd); fclose(in); fail(err, err_cap, "Bad zip directory"); return -1; }

    int found = 0, too_big = 0; uint32_t pos = 0, loff = 0, csize = 0, usize = 0, crc = 0; uint16_t method = 0; char base[160] = "";
    for (unsigned i = 0; i < count && i < GAMES_ARCHIVE_MAX_ENTRIES && pos + 46 <= cd_size && !found; ++i) {
        const uint8_t *h = cd + pos;
        if (rd32(h) != 0x02014b50u) break;
        uint16_t flags = rd16(h + 8), nl = rd16(h + 28), xl = rd16(h + 30), cl = rd16(h + 32);
        if (pos + 46u + nl + xl + cl > cd_size) break;
        char name[260]; size_t n = nl < sizeof(name) - 1 ? nl : sizeof(name) - 1;
        memcpy(name, h + 46, n); name[n] = '\0';
        pos += 46u + nl + xl + cl;
        if (n == 0 || name[n - 1] == '/' || (flags & 1)) continue;
        const char *b = name;                              /* path traversal: basename only */
        for (const char *q = name; *q; ++q) if (*q == '/' || *q == '\\') b = q + 1;
        if (!b[0] || !ext_ok(b, exts)) continue;
        uint32_t us = rd32(h + 24);
        if (us > GAMES_ARCHIVE_MAX_BYTES) { too_big = 1; continue; }
        method = rd16(h + 10); if (method != 0 && method != 8) continue;
        crc = rd32(h + 16); csize = rd32(h + 20); usize = us; loff = rd32(h + 42);
        size_t k = 0;
        for (; b[k] && k < sizeof(base) - 1; ++k) base[k] = (b[k] == ' ' || b[k] == '\'' || b[k] < 32 || b[k] == 127) ? '_' : b[k];
        base[k] = '\0';
        found = 1;
    }
    free(cd);
    if (!found) { fclose(in); fail(err, err_cap, too_big ? "Rom in zip is too large" : "No supported rom in zip"); return -1; }

    uint8_t lh[30];
    if (fseek(in, (long)loff, SEEK_SET) != 0 || fread(lh, 1, 30, in) != 30 || rd32(lh) != 0x04034b50u) { fclose(in); fail(err, err_cap, "Bad zip entry"); return -1; }
    long data_off = (long)loff + 30 + rd16(lh + 26) + rd16(lh + 28);
    if (data_off + (long)csize > fsz) { fclose(in); fail(err, err_cap, "Bad zip entry"); return -1; }
    m->in = in; m->off = data_off; m->csize = csize; m->usize = usize; m->crc = crc; m->method = method;
    memcpy(m->base, base, sizeof(base));
    return 0;
}

/* The same file in memory, for looking at a game without starting it: touches nothing of the running one. */
void *games_archive_load(const char *zip_path, const char *exts, size_t *size) {
    member_t m;
    char *buf = NULL;
    *size = 0;
    if (find_member(zip_path, exts, &m, NULL, 0) != 0) return NULL;
    FILE *out = m.usize <= GAMES_ARCHIVE_MAX_LOAD ? open_memstream(&buf, size) : NULL;
    int rc = out ? copy_member(m.in, m.off, m.method, m.csize, m.usize, m.crc, out) : -1;
    if (out && fclose(out) != 0) rc = -1;
    fclose(m.in);
    if (rc == 0) return buf;
    free(buf);
    *size = 0;
    return NULL;
}

int games_archive_extract(const char *zip_path, const char *exts, char *out_path, size_t cap, char *err, size_t err_cap) {
    member_t m;
    if (find_member(zip_path, exts, &m, err, err_cap) != 0) return -1;
    const char *tmp = getenv("POCKETOS_ROM_CACHE");
    char root[256];
    if (tmp && tmp[0]) snprintf(root, sizeof(root), "%.250s", tmp); else snprintf(root, sizeof(root), "/tmp/pocketos/rom-cache");
    games_archive_cleanup();
    char parent[256]; snprintf(parent, sizeof(parent), "%s", root);
    char *sl = strrchr(parent, '/'); if (sl && sl != parent) { *sl = '\0'; mkdir(parent, 0755); }
    mkdir(root, 0755);
    rm_tree_files(root);                                   /* purge leftovers from crashed runs: keeps the cache bounded */
    uint32_t hash = 2166136261u;
    for (const char *q = zip_path; *q; ++q) hash = (hash ^ (uint8_t)*q) * 16777619u;
    snprintf(g_dir, sizeof(g_dir), "%.256s/%08x", root, hash);
    if (mkdir(g_dir, 0700) != 0) { g_dir[0] = '\0'; fclose(m.in); fail(err, err_cap, "Cannot create rom cache"); return -1; }
    snprintf(g_file, sizeof(g_file), "%.300s/%.80s", g_dir, m.base);
    static int hooked; if (!hooked) { hooked = 1; atexit(games_archive_cleanup); }
    FILE *out = fopen(g_file, "wb");
    int rc = out ? copy_member(m.in, m.off, m.method, m.csize, m.usize, m.crc, out) : -1;
    if (out && fclose(out) != 0) rc = -1;
    fclose(m.in);
    if (rc != 0) { games_archive_cleanup(); fail(err, err_cap, "Zip extraction failed"); return -1; }
    snprintf(out_path, cap, "%s", g_file);
    return 0;
}

int games_archive_prepare(const char *rom_path, const char *core_so, const char *exts, char *xpath, size_t cap,
                          char *err, size_t err_cap) {
    if (!games_archive_is_archive(rom_path)) return games_m3u_prepare(rom_path, xpath, cap);   /* 1 = clean playlist copy */
    if (games_archive_core_keeps(core_so)) return 0;
    return games_archive_extract(rom_path, exts, xpath, cap, err, err_cap) == 0 ? 1 : -1;
}

void *games_archive_read(const char *path, size_t *size) {
    FILE *fp = fopen(path, "rb");
    void *buf = NULL;
    *size = 0;
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    rewind(fp);
    if (sz > 0 && (buf = malloc((size_t)sz)) != NULL) *size = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    return buf;
}
