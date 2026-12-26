/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Cross-domain "open this file" hand-off. Domains cannot include each other,
 * so the caller (Files, Search) parks one request here and then shell_push()es
 * the target domain; the target's on_enter takes it. One slot: a newer request
 * replaces an older one, and a request for another domain is never taken. */
#include <stddef.h>
#include "core/types.h"

/* path: absolute file path (nullable); title: match by title when no path is
 * known, e.g. a Search hit (nullable). */
void open_request_set(domain_id_t target, const char *path, const char *title);
/* For DOMAIN_GAMES in place of a path: the games played last (Home > Recents). */
#define OPEN_GAMES_RECENTS "@recents"
/* 1 and fills path/title (either may come back empty) when a request for
 * `target` is pending; the slot is cleared. 0 otherwise. */
int  open_request_take(domain_id_t target, char *path, size_t pcap, char *title, size_t tcap);

/* 1 when the Photos app can show this file name (JPEG, PNG, BMP, GIF first frame). */
int  open_is_photo(const char *name);
