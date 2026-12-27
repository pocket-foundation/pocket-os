/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Small file helpers. Whole files are written to <path>.tmp and renamed into
 * place, so a full card or a power cut keeps the old file, never half a new
 * one. durable = also fsync: for what the user made (positions, settings,
 * save states), not for caches. */
#include <spawn.h>
#include <stdio.h>
#include <sys/types.h>

/* a then b (either may be empty). 0 ok, -1 = the old file is untouched. */
int   fsx_write(const char *path, const void *a, size_t an, const void *b, size_t bn, int durable);

/* The same for text written piece by piece:
 *   fsx_out_t o;  FILE *f = fsx_begin(&o, path);  if (!f) return -1;
 *   fprintf(f, ...);  return fsx_commit(&o, durable); */
typedef struct { FILE *f; char path[700], tmp[710]; } fsx_out_t;
FILE *fsx_begin(fsx_out_t *o, const char *path);   /* NULL: can't write there */
int   fsx_commit(fsx_out_t *o, int durable);       /* 0 ok, -1 = the old file is untouched */

int   fsx_pipe(int p[2]);                          /* pipe() that spawned programs don't inherit */
/* SDL threads run with most signals blocked, and a program started from one inherits that: a service
 * switched on in Settings never heard "stop" or that its child ended (an SSH login that could not
 * exit, 2026-12-27). Everything that starts a program from a thread uses one of these. */
int   fsx_spawn(pid_t *pid, const char *file, const posix_spawn_file_actions_t *fa, char *const argv[]);   /* posix_spawnp, no signal blocked */
void  fsx_child_signals(void);                     /* the same, in the child after fork() */
void  str_copy(char *dst, size_t cap, const char *src);   /* cut to fit, always terminated */
void  str_size(char *out, size_t cap, long long bytes);   /* "512 B", "4.1 MB", "1.25 GB" */
