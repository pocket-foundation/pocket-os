/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd: small files, the run folder and helper programs, for what it does while a PortMaster port runs. */
#pragma once

#include <stddef.h>

const char *ps_run(const char *name, char *out, size_t cap);   /* <run>/<name> */
int  ps_there(const char *name);                    /* <run>/<name> exists */
int  ps_int(const char *path, int none);            /* the number in a file */
int  ps_word(const char *path, char *out, size_t cap);   /* its first line; 0 = read */
int  ps_put(const char *path, const char *text);    /* 0 = written; never creates a file in /sys */
void ps_touch(const char *name, int there);         /* <run>/<name>: make it or take it away */
void ps_spawn(const char *env, const char *const argv[]);   /* fire and forget; env "KEY=value" or NULL */
