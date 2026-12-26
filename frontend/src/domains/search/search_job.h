/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Search: index refresh on open (one short worker) and the query (search_job.c). */
#include "domains/search/search_index.h"

void     sj_prepare(void);     /* Search opened: rebuild stale indexes off the UI thread */
int      sj_indexing(void);    /* the refresh worker still runs */
unsigned sj_gen(void);         /* bumps as each source is ready: re-run the shown query */
/* Fills top[SK_COUNT] for query (raw text; folded here). Empty query = no hits. */
void     sj_query(const char *query, si_top_t top[SK_COUNT]);
