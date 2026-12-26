/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Discs a games system folder already lists through a playlist or sheet
 * (core/disc_refs.h): the .m3u entries, each .cue's FILE tracks, and the
 * .img / .mdf behind a .ccd / .mds. search_src.c skips them, so search shows
 * "Final Fantasy VII", not its three discs (the games shelf does the same). */
#include "core/disc_refs.h"

/* Walks sysdir to max_depth (the search walk's own depth, same hidden-folder rule). */
void si_disc_refs(const char *sysdir, int max_depth, disc_set_t *out);
