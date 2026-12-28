/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* RetroAchievements while a game runs (docs/ux/achievements.md): start here. The site's own library
 * (vendor/rcheevos) looks at the game's memory after every frame; this feeds it, gives it the network and
 * turns what it reports into the card, the sound and the list. Main thread only.
 * Files: achv.c (this), achv_req.c (network), achv_hash.c (which game), achv_data.c (kept on the card),
 * achv_keep.c (playing without Wi-Fi),
 * achv_off.c (getting that for all games), achv_card.c (the card while playing), achv_list.c (the list), core/achv_account.c (sign in). Casual mode
 * only: save states, rewind and cheats stay as they are. */
#include "domains/games/achv_data.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *system, *path;                    /* roms folder ("nes"), the file the game came from */
    const char *file;                             /* the file to look at: unpacked if it was packed */
    void       *data; size_t size;                /* its bytes when we read them (taken over), else NULL */
    const char *core, *version;
    void     *(*mem)(unsigned id); size_t (*mem_size)(unsigned id);
} achv_game_t;

uint32_t achv_console(const char *system);         /* the site's number for a roms folder, 0 = not followed here */
int  achv_wanted(const char *system);             /* an account, a system we know, not incognito; remembers why not */
void achv_begin(const achv_game_t *g);
void achv_end(void);                              /* before the core goes */
bool achv_env(unsigned cmd, void *data);          /* the core tells where its memory is */
void achv_frame(void);                            /* after every frame of the core, hidden ones too */
void achv_tick(int playing);                      /* every turn of the main loop */
void achv_reset(void);

/* What was counted so far ("collect 100 coins"), beside a save state. malloc'd, NULL = nothing to keep. */
void *achv_progress(size_t *n);
void  achv_progress_set(const void *buf, size_t n);   /* NULL = counting starts anew */

int  achv_count(int *got, int *all);              /* of the running game; 0 = it has none */
/* How it stands with the running game, for the line in its menu (a game that isn't followed says why). */
typedef enum { ACHV_NO_SYSTEM = 0, ACHV_SIGN_IN, ACHV_OLD_KEY, ACHV_PRIVATE, ACHV_CHECKING, ACHV_COUNTS, ACHV_NO_SET, ACHV_NO_FILE, ACHV_NO_NET } achv_why_t;
achv_why_t  achv_why(void);
const char *achv_why_value(void);                 /* "3 of 6", "Checking...", "No connection" */
const char *achv_why_say(void);                   /* the same as a sentence, when A is pressed */
void        achv_retry(void);                     /* asks the site again now */
const char *achv_running_key(void);               /* achv_data.h; what is known is on the card when asked */
