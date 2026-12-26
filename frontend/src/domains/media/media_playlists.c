/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L   /* strdup, strtok_r: undeclared they return int, a cut pointer on the device */
/* Playlists on top of pocket-musicd: the .m3u8 files in <music>/playlists
 * (daemons/pocket-musicd/music_playlists.h). The daemon reads and writes them
 * (atomic tmp + rename); this side keeps the parsed PLAYLISTS reply and sends
 * the edits (PLNEW / PLADD / PLRM / PLMOVE / PLREN / PLDEL). Refetched only when
 * the daemon's list generation changes (media_session_sync), never polled. */
#include "domains/media/media_session.h"
#include "domains/media/media_session_priv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_PL 200

typedef struct { int pos; char *label; } ui_missing_t;
typedef struct {
    char          name[128];
    int          *idx;    /* library index per item, -1 = unavailable */
    int           n;
    ui_missing_t *miss;   /* labels of the unavailable items */
    int           nmiss;
} ui_playlist_t;

static ui_playlist_t g_pl[MAX_PL];
static int g_npl;

static void clear(void) {
    for (int i = 0; i < g_npl; ++i) {
        for (int k = 0; k < g_pl[i].nmiss; ++k) free(g_pl[i].miss[k].label);
        free(g_pl[i].miss);
        free(g_pl[i].idx);
    }
    memset(g_pl, 0, sizeof(g_pl[0]) * (size_t)g_npl);
    g_npl = 0;
}

static void add_missing(ui_playlist_t *pl, const char *line) {
    char *bar = strchr(line, '|');
    if (!bar) return;
    ui_missing_t *n = realloc(pl->miss, (size_t)(pl->nmiss + 1) * sizeof(ui_missing_t));
    if (!n) return;
    pl->miss = n;
    n[pl->nmiss].pos = atoi(line);
    if ((n[pl->nmiss].label = strdup(bar + 1)) != NULL) pl->nmiss++;
}

/* "name|i,i,-1,..." per playlist, then "?pos|label" per unavailable item. */
void media_lists_refresh(void) {
    clear();
    char *buf = music_client_cmd_alloc("PLAYLISTS", NULL);
    if (!buf) return;
    char *save = NULL;
    for (char *line = strtok_r(buf, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        if (line[0] == '?') { if (g_npl > 0) add_missing(&g_pl[g_npl - 1], line + 1); continue; }
        char *bar = strchr(line, '|');
        if (!bar || g_npl >= MAX_PL) continue;
        *bar = '\0';
        ui_playlist_t *pl = &g_pl[g_npl];
        snprintf(pl->name, sizeof(pl->name), "%.127s", line);
        int n = bar[1] ? 1 : 0;
        for (const char *c = bar + 1; *c; ++c) if (*c == ',') n++;
        pl->idx = n > 0 ? malloc((size_t)n * sizeof(int)) : NULL;
        for (char *p = bar + 1; pl->idx && *p && pl->n < n;) {
            char *end = NULL;
            long v = strtol(p, &end, 10);
            if (end == p) break;
            pl->idx[pl->n++] = (int)v;
            p = (*end == ',') ? end + 1 : end;
        }
        g_npl++;
    }
    free(buf);
}

int media_playlist_count(void) { return g_npl; }
const char *media_playlist_name(int i) { return (i >= 0 && i < g_npl) ? g_pl[i].name : ""; }
const int *media_playlist_tracks(int i, int *out_n) {
    if (i < 0 || i >= g_npl) { *out_n = 0; return NULL; }
    *out_n = g_pl[i].n;
    return g_pl[i].idx;
}

const char *media_playlist_missing(int i, int pos) {
    if (i < 0 || i >= g_npl) return "";
    for (int k = 0; k < g_pl[i].nmiss; ++k) if (g_pl[i].miss[k].pos == pos) return g_pl[i].miss[k].label;
    return "";
}

int media_playlist_find(const char *name) {
    for (int i = 0; name && i < g_npl; ++i) if (strcmp(g_pl[i].name, name) == 0) return i;
    for (int i = 0; name && i < g_npl; ++i) {   /* case ignored, as on the card */
        const char *a = g_pl[i].name, *b = name;
        while (*a && *b && (*a | 0x20) == (*b | 0x20)) { a++; b++; }
        if (!*a && !*b) return i;
    }
    return -1;
}

int media_playlist_has(int i, int lib_idx) {
    if (i < 0 || i >= g_npl || lib_idx < 0) return 0;
    for (int k = 0; k < g_pl[i].n; ++k) if (g_pl[i].idx[k] == lib_idx) return 1;
    return 0;
}

/* ---- edits ---- */

static void say(char *err, size_t cap, const char *resp) {
    if (!err || !cap) return;
    const char *w = strncmp(resp, "ERR ", 4) == 0 ? resp + 4 : "";
    if (!resp[0]) snprintf(err, cap, "The music service isn't running");
    else if (!strncmp(w, "exists", 6)) snprintf(err, cap, "A playlist with that name already exists");
    else if (!strncmp(w, "name", 4)) snprintf(err, cap, "That name can't be used");
    else if (!strncmp(w, "none", 4)) snprintf(err, cap, "That playlist is gone");
    else if (!strncmp(w, "full", 4)) snprintf(err, cap, "The playlist is full");
    else if (!strncmp(w, "empty", 5)) snprintf(err, cap, "Nothing here can be added");
    else snprintf(err, cap, "Couldn't save the playlist");
}

/* Sends one edit; the gen bump refetches. 0 = ok (resp holds "OK ..."). */
static int edit(const char *cmd, char *resp, size_t rcap, char *err, size_t ecap) {
    resp[0] = '\0';
    if (music_client_cmd(cmd, resp, rcap) != 0) resp[0] = '\0';
    if (strncmp(resp, "OK", 2) != 0) { say(err, ecap, resp); return -1; }
    media_session_sync();
    return 0;
}

static int send_items(const char *verb, const char *name, const char *src, int *added, char *err, size_t cap) {
    size_t n = strlen(name) + (src ? strlen(src) : 0) + 16;
    char *cmd = malloc(n), resp[64];
    if (!cmd) return -1;
    if (src && src[0]) snprintf(cmd, n, "%s %s\t%s", verb, name, src);
    else snprintf(cmd, n, "%s %s", verb, name);
    int rc = edit(cmd, resp, sizeof(resp), err, cap);
    free(cmd);
    if (rc == 0 && added) *added = atoi(resp + 3);
    return rc;
}

int media_pl_new(const char *name, const char *src, int *added, char *err, size_t cap) {
    return send_items("PLNEW", name, src, added, err, cap);
}

int media_pl_add(const char *name, const char *src, int *added, char *err, size_t cap) {
    return send_items("PLADD", name, src, added, err, cap);
}

int media_pl_remove(const char *name, int pos) {
    char cmd[200], resp[32];
    snprintf(cmd, sizeof(cmd), "PLRM %.160s\t%d", name, pos);
    return edit(cmd, resp, sizeof(resp), NULL, 0);
}

int media_pl_move(const char *name, int from, int to) {
    char cmd[200], resp[32];
    if (from == to) return 0;
    snprintf(cmd, sizeof(cmd), "PLMOVE %.160s\t%d\t%d", name, from, to);
    return edit(cmd, resp, sizeof(resp), NULL, 0);
}

int media_pl_rename(const char *name, const char *to, char *err, size_t cap) {
    char cmd[360], resp[32];
    snprintf(cmd, sizeof(cmd), "PLREN %.160s\t%.160s", name, to);
    return edit(cmd, resp, sizeof(resp), err, cap);
}

int media_pl_delete(const char *name) {
    char cmd[200], resp[32];
    snprintf(cmd, sizeof(cmd), "PLDEL %.160s", name);
    return edit(cmd, resp, sizeof(resp), NULL, 0);
}

/* What the daemon accepts as a new name (music_playlists.c pl_name_ok), with
 * the reason in words. 0 = ok. */
int media_pl_name_check(const char *n, char *why, size_t cap) {
    size_t len = strlen(n);
    int chars = 0;
    if (len == 0) { snprintf(why, cap, "Type a name first"); return -1; }
    for (const unsigned char *p = (const unsigned char *)n; *p; ++p) {
        if (*p < 0x20 || *p == 0x7F) { snprintf(why, cap, "Names can't contain control characters"); return -1; }
        if (strchr("\"*/:<>?\\|", *p)) { snprintf(why, cap, "Names can't contain %c", *p); return -1; }
        if ((*p & 0xC0) != 0x80) chars++;
    }
    if (n[0] == ' ' || n[0] == '.') { snprintf(why, cap, "Names can't start with a space or a dot"); return -1; }
    if (n[len - 1] == ' ' || n[len - 1] == '.') { snprintf(why, cap, "Names can't end with a space or a dot"); return -1; }
    if (chars > 40) { snprintf(why, cap, "40 characters at most"); return -1; }
    return 0;
}

void media_pl_default_name(char *out, size_t cap) {
    for (int k = 1; k <= g_npl + 1; ++k) {
        snprintf(out, cap, "Playlist %d", k);
        if (media_playlist_find(out) < 0) return;
    }
}
