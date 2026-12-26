/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include "core/screen.h"

/* Small launch-time modals of the games wall (drawn over the dimmed wall):
 *  - bios sheet: a game needs a BIOS file that is missing or doesn't match;
 *  - resume prompt: "continue where you left off?" when the game has an auto state;
 *  - bios info sheet: every BIOS file of a system and its status (Emulation settings, saves_app.c).
 * Console ui draws both bios sheets as the "needs a bios" sheet (games_bios_sheet.c). */

enum { PROMPT_NONE = 0, PROMPT_BIOS, PROMPT_RESUME, PROMPT_BIOS_INFO };
enum { PR_STAY = 0, PR_CANCEL, PR_LAUNCH, PR_CONTINUE, PR_FRESH };

/* status: BIOS_MISSING or BIOS_BAD (games_bios.h); files: names as found (case kept);
 * con / rom_path: the game (console ui lists what it expects, games_bios_sheet.c). */
void        games_prompt_bios(int status, const char *files, int hle, int con, const char *rom_path);
void        games_prompt_resume(void);
void        games_prompt_bios_info(int con);
void        games_prompt_close(void);
int         games_prompt_open(void);                 /* PROMPT_* */
int         games_prompt_on_action(input_action_t act);   /* PR_* */
void        games_prompt_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *games_prompt_hint(void);
