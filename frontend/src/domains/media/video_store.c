/* SPDX-License-Identifier: AGPL-3.0-only */
/* Per-video track memory next to the resume positions (prefs dir):
 * video_tracks.tsv, one line per video, most recent first, at most
 * STORE_MAX lines:  path \t aid \t sid \t delay_ms \t size \t pos \t sub_ext
 * The "*" line keeps the last subtitle size / position as the default for
 * videos that were never adjusted. Written only when something changed
 * (atomic rename), never in snapshot mode. */
#define _POSIX_C_SOURCE 200809L
#include "domains/media/video_player.h"
#include "domains/media/video_player_priv.h"
#include "core/dev_mode.h"
#include "core/prefs.h"
#include "core/fsx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STORE_MAX 200
#define LINE_MAX_ 1400

static int store_path(char *out, size_t cap) {
    char dir[600];
    prefs_dir(dir, sizeof(dir));
    if (!dir[0] || dev_snapshot_active()) return 0;
    snprintf(out, cap, "%.600s/video_tracks.tsv", dir);
    return 1;
}

static void defaults(vp_choice_t *c) {
    memset(c, 0, sizeof(*c));
    c->aid = -1;
    c->sid = -1;
    c->size = 1;   /* medium */
}

/* Splits "key\tfields..." in place; returns the fields part or NULL. */
static char *split_key(char *line) {
    char *nl = strchr(line, '\n');
    if (nl) *nl = '\0';
    char *tab = strchr(line, '\t');
    if (!tab) return NULL;
    *tab = '\0';
    return tab + 1;
}

static void parse(const char *f, vp_choice_t *c, int with_tracks) {
    int aid = -1, sid = -1, delay = 0, size = 1, pos = 0, n = 0;
    if (sscanf(f, "%d\t%d\t%d\t%d\t%d%n", &aid, &sid, &delay, &size, &pos, &n) < 5) return;
    if (size >= 0 && size < VIDEO_SUB_SIZES) c->size = size;
    if (pos >= 0 && pos < VIDEO_SUB_POSITIONS) c->pos = pos;
    if (!with_tracks) return;
    c->aid = aid;
    c->sid = sid;
    c->delay_ms = (delay < -VIDEO_SUB_DELAY_MAX || delay > VIDEO_SUB_DELAY_MAX) ? 0 : delay;
    const char *ext = f + n;
    if (*ext == '\t') snprintf(c->sub_ext, sizeof(c->sub_ext), "%.127s", ext + 1);
}

void vp_store_load(const char *path, vp_choice_t *out) {
    defaults(out);
    char fn[640], line[LINE_MAX_];
    if (!path || !store_path(fn, sizeof(fn))) return;
    FILE *fp = fopen(fn, "r");
    if (!fp) return;
    int found = 0;
    while (fgets(line, sizeof(line), fp)) {
        char *f = split_key(line);
        if (!f) continue;
        if (strcmp(line, "*") == 0 && !found) parse(f, out, 0);
        else if (!found && strcmp(line, path) == 0) { parse(f, out, 1); found = 1; }
    }
    fclose(fp);
}

static void write_line(FILE *fp, const char *key, const vp_choice_t *c) {
    fprintf(fp, "%s\t%d\t%d\t%d\t%d\t%d\t%s\n", key, c->aid, c->sid, c->delay_ms, c->size, c->pos, c->sub_ext);
}

void vp_store_save(const char *path, const vp_choice_t *c) {
    char fn[640], line[LINE_MAX_];
    if (!path || !path[0] || strchr(path, '\t') || strchr(path, '\n') || !store_path(fn, sizeof(fn))) return;
    fsx_out_t o;
    FILE *out = fsx_begin(&o, fn);
    if (!out) return;
    vp_choice_t glob = *c;   /* size / position also become the default */
    glob.aid = glob.sid = -1; glob.delay_ms = 0; glob.sub_ext[0] = '\0';
    write_line(out, "*", &glob);
    write_line(out, path, c);
    FILE *in = fopen(fn, "r");
    int kept = 1;
    while (in && kept < STORE_MAX && fgets(line, sizeof(line), in)) {
        char copy[LINE_MAX_];
        snprintf(copy, sizeof(copy), "%s", line);
        if (!split_key(copy) || strcmp(copy, "*") == 0 || strcmp(copy, path) == 0) continue;
        fputs(line, out);
        if (!strchr(line, '\n')) fputc('\n', out);
        kept++;
    }
    if (in) fclose(in);
    fsx_commit(&o, 0);
}
