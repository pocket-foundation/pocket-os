/* SPDX-License-Identifier: AGPL-3.0-only */
/* PortMaster art: each port keeps its picture in its own folder, named in
 * <ports>/<dir>/port.json ("items" lists "<Name>.sh", attr.image.screenshot /
 * cover; console ui tries cover.* first). Read only when a port tile needs a
 * cover (no scan at startup). */
#include "domains/games/games_cover_port.h"
#include "core/ui.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static int readable(const char *p) {
    struct stat st;
    return stat(p, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size <= 8 * 1024 * 1024;
}

/* Value of "key": "value" after `from` in json (no escapes needed for file names). */
static int json_str(const char *from, const char *key, char *out, size_t cap) {
    char pat[48];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *k = strstr(from, pat);
    if (!k) return 0;
    const char *q = strchr(k + strlen(pat), '"');
    if (!q) return 0;
    const char *e = strchr(q + 1, '"');
    if (!e || e == q + 1 || (size_t)(e - q - 1) >= cap) return 0;
    snprintf(out, cap, "%.*s", (int)(e - q - 1), q + 1);
    return strchr(out, '/') == NULL && strstr(out, "..") == NULL;   /* a file in the port's folder */
}

static int try_dir(const char *pdir, const char *json, char *out, size_t cap) {
    char name[160];
    /* console ui: the port's own cover first (a portrait box suits the slim ports cells) */
    static const char *const box[] = {"cover.png", "cover.jpg"};
    for (int i = 0; ui_console() && i < 2; ++i)
        if (snprintf(out, cap, "%s/%s", pdir, box[i]) < (int)cap && readable(out)) return 1;
    const char *img = json ? strstr(json, "\"image\"") : NULL;
    static const char *const keys[] = {"cover", "screenshot"};
    for (int i = 0; img && i < 2; ++i)
        if (json_str(img, keys[i], name, sizeof(name)) && snprintf(out, cap, "%s/%s", pdir, name) < (int)cap && readable(out))
            return 1;
    static const char *const stems[] = {"cover.png", "cover.jpg", "screenshot.png", "screenshot.jpg"};
    for (int i = 0; i < 4; ++i)
        if (snprintf(out, cap, "%s/%s", pdir, stems[i]) < (int)cap && readable(out)) return 1;
    return 0;
}

int games_cover_port(const char *sh_path, char *out, size_t cap) {
    const char *slash = sh_path ? strrchr(sh_path, '/') : NULL;
    if (!slash) return 0;
    char ports[512], want[200];
    snprintf(ports, sizeof(ports), "%.*s", (int)(slash - sh_path), sh_path);
    if (snprintf(want, sizeof(want), "\"%s\"", slash + 1) >= (int)sizeof(want)) return 0;
    DIR *d = opendir(ports);
    if (!d) return 0;
    struct dirent *e;
    int found = 0;
    static char buf[16384];
    while (!found && (e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.' || strcmp(e->d_name, "PortMaster") == 0) continue;
        char pdir[768], pj[800];
        snprintf(pdir, sizeof(pdir), "%s/%s", ports, e->d_name);
        snprintf(pj, sizeof(pj), "%s/port.json", pdir);
        FILE *f = fopen(pj, "r");
        if (!f) continue;
        size_t n = fread(buf, 1, sizeof(buf) - 1, f);
        fclose(f);
        buf[n] = '\0';
        if (strstr(buf, want)) found = try_dir(pdir, buf, out, cap);
    }
    closedir(d);
    return found;
}
