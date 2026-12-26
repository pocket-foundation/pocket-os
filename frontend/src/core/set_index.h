/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The names of every setting, so that search can list them without knowing the
 * settings screen (domains cannot include each other). Settings publishes its
 * rows once at start; find in settings and global search ask the same question
 * here. A hit is opened with
 *   open_request_set(DOMAIN_SETTINGS, "row:<id>", NULL). */

typedef struct {
    int id;
    const char *name, *cat;    /* as shown */
    const char *words;         /* everyday and older names, space separated */
    const char *help;
} set_index_row_t;

/* rows must stay valid (static). */
void set_index_publish(const set_index_row_t *rows, int n);
const set_index_row_t *set_index_at(int i);
/* Rows that hold every word of text, best first: positions for set_index_at(),
 * at most max. Returns how many were written; scores (nullable) get the rank. */
int  set_index_find(const char *text, int *out, int *scores, int max);
