/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The maker's code of the running game ("SLUS-00594", "ULUS-10041"), for the in-game menu. PlayStation and Dreamcast: the
 * core says it while it loads, whatever the disc format; PSP: PARAM.SFO; GBA, SNES, Mega Drive and later GBC games: their header.
 * Systems without one (NES, most of Game Boy, arcade) have none. */

void        games_code_begin(const char *system);   /* before the core is asked anything; forgets the last game's */
int         games_code_env(unsigned cmd, void *data);   /* the log interface, for every core: N64 crashes without one; 0 = not ours */
void        games_code_file(const char *path);      /* the game file the core got (unpacked), while it exists */
const char *games_code(void);                       /* "" = none */
void        games_code_line(const char *line);      /* one line a core said (games_code_env(), test) */
