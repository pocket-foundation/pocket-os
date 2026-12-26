/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* User preferences shared across domains (settings.conf, see sys_prefs_t in
 * core/sys_hw.h). Settings writes them; every other domain only reads.
 * prefs_get() is a cached copy: no file I/O per call. */

#include <stddef.h>
#include "core/sys_hw.h"

const sys_prefs_t *prefs_get(void);
/* Directory holding settings.conf (for small state files such as the video
 * resume positions). Empty string when there is none. */
void prefs_dir(char *out, size_t cap);

/* "show hidden folders" filter for directory listings: 1 = leave the entry out.
 * Off: dot-entries and folders that contain a file named ".hidden" are hidden.
 * On: only "." and ".." are hidden. is_dir < 0 = unknown (stat it). */
int  prefs_hide_entry(const char *dir, const char *name, int is_dir);

/* Body text size of the reader for prefs reader_size 0..3. */
int  prefs_reader_px(int size_idx);
