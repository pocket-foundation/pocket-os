/* SPDX-License-Identifier: AGPL-3.0-only */
/* scraper.conf (docs/ux/scraper.md §5.1): the choices pocket-scraper reads on
 * every start, so they survive a pause / resume (region, match by file,
 * similar names, details). <card>/.pocketos/scraper.conf, written atomically;
 * other lines are kept. */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/art_priv.h"
#include "core/dev_mode.h"
#include "core/prefs.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static art_conf_t g_c;
static int g_loaded;

static const char *const k_det[] = {"names", "tidy", "date", "genre", "players"};
#define NDET 5u

static void conf_path(char *out, size_t cap) {
    const char *e = getenv("POCKET_SCRAPER_CONF");
    if (e && e[0]) { snprintf(out, cap, "%s", e); return; }
    char d[512];
    prefs_dir(d, sizeof(d));
    snprintf(out, cap, "%s/scraper.conf", d[0] ? d : "/tmp");
}

static void defaults(void) {
    memset(&g_c, 0, sizeof(g_c));
    snprintf(g_c.region, sizeof(g_c.region), "us,eu,wor,jp");
    g_c.hash = g_c.ask_unsure = 1;
    g_c.details = ART_D_ALL;
}

void art_conf_reload(void) {
    char p[600], line[512];
    conf_path(p, sizeof(p));
    if (!getenv("POCKET_SCRAPER_CONF")) setenv("POCKET_SCRAPER_CONF", p, 0);   /* both sides use the same file */
    defaults();
    g_loaded = 1;
    FILE *f = fopen(p, "r");
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        char *v = strchr(line, '=');
        if (!v) continue;
        *v++ = '\0';
        if (!strcmp(line, "region") && v[0]) snprintf(g_c.region, sizeof(g_c.region), "%s", v);
        else if (!strcmp(line, "hash")) g_c.hash = strcmp(v, "0") != 0;
        else if (!strcmp(line, "unsure")) g_c.ask_unsure = strcmp(v, "use") != 0;
        else if (!strcmp(line, "details")) {
            g_c.details = 0;
            for (char *t = strtok(v, ","); t; t = strtok(NULL, ","))
                for (unsigned i = 0; i < NDET; ++i) if (!strcmp(t, k_det[i])) g_c.details |= 1u << i;
        }
    }
    fclose(f);
}

const art_conf_t *art_conf(void) {
    if (!g_loaded) art_conf_reload();
    return &g_c;
}

/* Rewrites the file with one key changed (other lines kept). Snapshot runs keep
 * the change in memory only. */
static void save_key(const char *key, const char *val) {
    if (dev_snapshot_active()) return;
    char p[600], tmp[620], line[512];
    conf_path(p, sizeof(p));
    snprintf(tmp, sizeof(tmp), "%s.tmp", p);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return;
    FILE *out = fdopen(fd, "w");
    if (!out) { close(fd); return; }
    FILE *in = fopen(p, "r");
    int done = 0;
    size_t kl = strlen(key);
    while (in && fgets(line, sizeof(line), in)) {
        if (!strncmp(line, key, kl) && line[kl] == '=') { if (!done) fprintf(out, "%s=%s\n", key, val); done = 1; }
        else fputs(line, out);
    }
    if (!done) fprintf(out, "%s=%s\n", key, val);
    if (in) fclose(in);
    int ok = fflush(out) == 0 && !ferror(out) && fsync(fileno(out)) == 0;
    ok = (fclose(out) == 0) && ok;
    chmod(tmp, 0600);
    if (!ok || rename(tmp, p) != 0) unlink(tmp);   /* card full: keep the old settings */
}

void art_conf_set(const char *key, const char *val) {
    art_conf();
    if (!strcmp(key, "region")) snprintf(g_c.region, sizeof(g_c.region), "%s", val);
    else if (!strcmp(key, "hash")) g_c.hash = strcmp(val, "0") != 0;
    else if (!strcmp(key, "unsure")) g_c.ask_unsure = strcmp(val, "use") != 0;
    save_key(key, val);
}

void art_conf_set_details(unsigned mask) {
    art_conf();
    g_c.details = mask & ART_D_ALL;
    char v[64] = "";
    for (unsigned i = 0; i < NDET; ++i)
        if (g_c.details & (1u << i)) { if (v[0]) strncat(v, ",", sizeof(v) - strlen(v) - 1); strncat(v, k_det[i], sizeof(v) - strlen(v) - 1); }
    save_key("details", v);
}
