/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The sound comes out of a browser on the network instead of this handheld
 * (docs/web-companion.md "One player"). The queue, the position and play /
 * pause stay in pocket-musicd; audio_engine.c hands its calls to this file
 * while a browser is the output. The browser follows STATUS and tells what it
 * really does with REPORT. `seq` bumps whenever the browser has to load or
 * jump; a report made for an older seq says only that the browser is there.
 * All calls are made under the daemon's big lock. */
#include "player.h"

/* The first seq after a start: a restarted daemon must not repeat one a browser still has. */
void remote_seed(int seq);

enum { ROUT_OK = 0, ROUT_BLOCKED = 1, ROUT_FAILED = 2 };   /* the browser wants a tap first / can't play this file */

int  remote_on(void);
void remote_begin(const char *id, const char *name);
void remote_end(void);
const char *remote_id(void);     /* "" = the handheld */
const char *remote_name(void);
void remote_rename(const char *name);
int  remote_seq(void);
void remote_keep_seq(int seq);   /* the browser that was given up is back: it still has this one */
int  remote_err(void);
int  remote_up(void);            /* it played, or stood ready paused, since it became the output */
int  remote_vol(void);           /* 0..100: how loud the browser is, apart from the handheld's own volume */
void remote_set_vol(int v);
int  remote_lost(int playing);   /* no word from the browser for too long */
double remote_last_pos(void);    /* the last place it said it was, nothing added */

/* state: playing | waiting | paused | ended | blocked | failed. -1 = not the output. */
int  remote_report(const char *id, int seq, double pos, double len, const char *state);

/* The audio_* calls while a browser is the output. */
void remote_load(int id, double pos, int run);
int  remote_arm(int id);
int  remote_cancel_next(void);
void remote_run(int run);
void remote_seek(double pos);
void remote_stop(void);
int  remote_loaded(void);
void remote_state(player_state_t *st);
