/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* Picture (shader), shape (aspect) and bezel per system (decision D10, 2026-12-13):
 * <prefs dir>/game-display.tsv, one "folder<TAB>shader<TAB>aspect<TAB>bezel<TAB>tone<TAB>high" line per
 * system the user changed. Read once per game start, written on change. */
void games_fx_sys_load(const char *folder);   /* game start: that system's settings, else its own look */
void games_fx_sys_defaults(void);             /* the running system's own look (reset display) */
void games_fx_sys_save(void);                 /* display & sound changed: keep them for this system */
