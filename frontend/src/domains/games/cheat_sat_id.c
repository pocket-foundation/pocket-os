/* SPDX-License-Identifier: AGPL-3.0-only */
/* Which regions a Saturn disc is made for, read from its first sector (cheat_sat_id.h). */
#include "domains/games/cheat_sat_id.h"
#include "domains/games/achv_chd.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

const char *cheat_sat_region_of(const unsigned char *b, size_t n) {
    if (n < 0x50 || memcmp(b, "SEGA SEGASATURN ", 16) != 0) return "";
    const unsigned char *area = b + 0x40;   /* ten letters, blanks after them */
    if (memchr(area, 'U', 10)) return " (USA)";
    if (memchr(area, 'E', 10)) return " (Europe)";
    return memchr(area, 'J', 10) ? " (Japan)" : "";
}

/* The file with the data: the first one a .cue names, or the .img / .mdf / .bin beside the others. */
static FILE *data_file(const char *path) {
    char p[1024], line[600];
    const char *dot = strrchr(path, '.'), *slash = strrchr(path, '/');
    if (!dot || strlen(path) + 8 > sizeof(p)) return NULL;
    if (strcasecmp(dot, ".cue") != 0) {
        const char *ext = strcasecmp(dot, ".ccd") == 0 ? ".img" : strcasecmp(dot, ".mds") == 0 ? ".mdf" : dot;
        snprintf(p, sizeof(p), "%.*s%s", (int)(dot - path), path, ext);
        return fopen(p, "rb");
    }
    FILE *cue = fopen(path, "r"), *f = NULL;
    for (int i = 0; cue && !f && i < 50 && fgets(line, sizeof(line), cue); ++i) {
        char *a = strchr(line, '"'), *e = a ? strchr(a + 1, '"') : NULL;
        if (!e || !strstr(line, "FILE")) continue;
        *e = '\0';
        int dir = slash ? (int)(slash - path) + 1 : 0;
        if ((size_t)snprintf(p, sizeof(p), "%.*s%s", dir, path, a + 1) < sizeof(p)) f = fopen(p, "rb");
        break;
    }
    if (cue) fclose(cue);
    return f;
}

const char *cheat_sat_region(const char *path) {
    unsigned char b[2048];
    size_t n = 0;
    if (!path || !path[0]) return "";
    if (achv_chd_is(path)) {
        void *d = achv_chd_open(path, ACHV_CHD_DATA);
        if (!d) return "";
        n = achv_chd_read(d, achv_chd_first(d), b, sizeof(b));
        achv_chd_close(d);
        return cheat_sat_region_of(b, n);
    }
    FILE *f = data_file(path);
    if (!f) return "";
    n = fread(b, 1, sizeof(b), f);
    fclose(f);
    int raw = n > 16 && b[0] == 0 && b[1] == 0xFF;   /* whole sectors: 16 bytes before the data */
    return cheat_sat_region_of(b + (raw ? 16 : 0), n - (raw ? 16 : 0));
}
