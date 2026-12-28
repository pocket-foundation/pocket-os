/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Talking to retroachievements.org, and the achievements it does not know of yet. Everything here
 * waits for the network or the card: worker threads only. curl does the talking; what is sent goes
 * to it through a pipe, never as an argument other programs could read. */
#include <stddef.h>

/* POST (post NULL: GET). The answer in *body (free() it, always ended with 0) and its length.
 * Returns the HTTP status, 0 = no answer (no Wi-Fi, no server). */
int   achv_http(const char *url, const char *post, char **body, size_t *len);
/* Files, one after another over one connection: n pairs of url, path. A path is only there when all of it is. */
void  achv_fetch(char *const *pairs, int n);
/* Who asks: "PocketOS/1.0.3 (Linux) Nestopia/1.53". NULL = no emulator (sign in). */
void  achv_agent(const char *core, const char *version);
/* retroachievements.org, or the one of $POCKET_RA_HOST (tests); NULL = the usual one. */
const char *achv_host(void);

/* Unlocked, not confirmed yet: <SD1>/.pocketos/achievements/unsent.tsv. Added before it is sent, taken
 * out when the server has it, so nothing earned is lost to a dead battery or missing Wi-Fi. */
void  achv_unsent_add(const char *user, unsigned id, const char *hash);
void  achv_unsent_done(const char *user, unsigned id);
int   achv_unsent_count(void);          /* of the signed-in user; any thread, reads the card once */
int   achv_unsent_of(const char *user, const char *hash, unsigned *id, long long *at, int max);   /* of one game */
void  achv_unsent_send(void);           /* sends what waits; stops at the first without an answer */
/* 1 = the server has it (or had it), 0 = it will never take it, -1 = ask again later. */
int   achv_award_answer(int status, const char *body, size_t len);
