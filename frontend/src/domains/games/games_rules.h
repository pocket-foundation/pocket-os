/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include "domains/games/games_library.h"

/* Post-scan ES-DE rules for one system folder's freshly scanned ROMs:
 *  - multi-disc: .m3u hides the discs it lists; .cue hides its .bin tracks
 *    (also .ccd -> .img, .mds -> .mdf);
 *  - gamelist.xml (<sysdir>/, <root>/gamelists/<sys>/, <root>/../ES-DE/gamelists/<sys>/):
 *    <name> title, <hidden>, <favorite>, <playcount>, <lastplayed>, cover image.
 * `hide[i]` is set for ROMs that must not be shown; the caller compacts them. */
void games_rules_apply(game_rom_t *roms, int n, unsigned char *hide,
                       const char *sysdir, const char *root, const char *sysname);
