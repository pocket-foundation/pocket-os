/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* One short pocket-scraper command at a time (search, preview, fetch, set,
 * accept-all, delete-art; docs/ux/scraper.md §12.2). The whole output
 * (<= 64 KB) is collected; the caller takes it once with its tag. A command that
 * edits (needs_lock) stops a running batch first; the batch resumes afterwards. */

#include <stddef.h>

enum {
    ART_CMD_NONE = 0,
    ART_CMD_STATUS,      /* internal (art_job_refresh_summary) */
    ART_CMD_SEARCH,
    ART_CMD_PREVIEW,
    ART_CMD_FETCH,
    ART_CMD_SET,
    ART_CMD_ACCEPT_ALL,
    ART_CMD_DELETE,
    ART_CMD_TRY_AGAIN,
    ART_CMD_ONE,         /* internal (core/art_one.c): one game's art / details */
};

/* args: subcommand and options, NULL-terminated (roots are appended). Replaces a
 * queued command that has not started yet. 0, or -1 when nothing can run. */
int  art_cmd_start(int tag, int needs_lock, const char *const *args);
/* 1 while a command of `tag` (0 = any) is queued or running. */
int  art_cmd_busy(int tag);
/* Takes a finished result of `tag` once: exit code, output (TAB lines). */
int  art_cmd_take(int tag, int *code, const char **out, size_t *len);
/* Drops a queued / finished command of `tag` (a running one is left to finish). */
void art_cmd_cancel(int tag);
void art_cmd_shutdown(void);
