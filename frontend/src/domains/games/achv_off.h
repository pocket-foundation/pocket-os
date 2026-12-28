/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Getting the achievements of all games in one go, so they count without Wi-Fi (docs/ux/achievements.md,
 * "Without Wi-Fi"). One job on its own thread: works out which games the site knows, then asks for them one
 * after another, about one request a second. It pauses while a game runs and goes on wherever the player is.
 * Main thread only. Files: achv_off.c (the job), achv_off_ask.c (what the site is asked), achv_off_list.c
 * (what is known about each file), achv_off_tab.c (the tab in Emulation settings). */
#include <stddef.h>

#define ACHV_OFF_SYS 16

typedef enum { AO_IDLE = 0, AO_LOOK, AO_RUN, AO_PAUSED, AO_NO_NET } achv_off_state_t;   /* LOOK: counting what is there */
typedef struct {
    int con;                       /* games_library.h */
    int all, ready, none;          /* games that have or may have achievements; ready; that have none */
} achv_off_sys_t;
typedef struct {
    achv_off_state_t st;
    int n, at;                     /* systems; the one it works on, -1 */
    int all, ready;                /* over all of them */
    int seen, see;                 /* files of `at` checked so far, of how many; see 0 = not at it */
    int todo;                      /* games of `at` still to be got, 0 = not getting any (yet) */
    int left_s;                    /* seconds, -1 = not known yet */
    achv_off_sys_t sys[ACHV_OFF_SYS];
} achv_off_t;

achv_off_t achv_off(void);                  /* a copy of how it stands */
void achv_off_look(void);                   /* counts again; nothing while it runs */
int  achv_off_start(int con, int again);    /* con -1 = all; again = also what is there already. 0 = started */
void achv_off_pause(int on);                /* also "try again" */
void achv_off_stop(void);                   /* what is there stays */
int  achv_off_drop(int con);                /* takes it off the card; con -1 = all */
int  achv_off_running(void);
/* Every turn of the main loop: what to tell the player when the job ended, NULL = nothing. Also sends the
 * achievements that waited for Wi-Fi once it is there. */
const char *achv_off_tick(int game_open, int *bad);
