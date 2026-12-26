/* SPDX-License-Identifier: AGPL-3.0-only */
#include "core/open_request.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

static struct { int pending; domain_id_t target; char path[1024]; char title[128]; } g_req;

void open_request_set(domain_id_t target, const char *path, const char *title) {
    g_req.pending = 1;
    g_req.target = target;
    snprintf(g_req.path, sizeof(g_req.path), "%s", path ? path : "");
    snprintf(g_req.title, sizeof(g_req.title), "%s", title ? title : "");
}

int open_request_take(domain_id_t target, char *path, size_t pcap, char *title, size_t tcap) {
    if (!g_req.pending || g_req.target != target) return 0;
    g_req.pending = 0;
    if (path && pcap) snprintf(path, pcap, "%s", g_req.path);
    if (title && tcap) snprintf(title, tcap, "%s", g_req.title);
    return 1;
}

int open_is_photo(const char *name) {
    const char *e = name ? strrchr(name, '.') : NULL;
    if (!e || !e[1]) return 0;
    ++e;
    return !strcasecmp(e, "jpg") || !strcasecmp(e, "jpeg") || !strcasecmp(e, "png") ||
           !strcasecmp(e, "bmp") || !strcasecmp(e, "gif");
}
