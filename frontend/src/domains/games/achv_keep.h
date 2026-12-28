/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* What a game needs to count achievements without Wi-Fi, on the card in <SD1>/.pocketos/achievements/offline:
 * <fingerprint>.set = the site's answer with its achievements (packed), <fingerprint>.got = what the player
 * has unlocked. Kept at every start with Wi-Fi and by Emulation settings (achv_off.h); given back in the
 * site's own form when the site can't be reached (achv_req.c). Any worker thread. */
#include <stddef.h>

typedef struct { unsigned id; long long at; } achv_got_t;   /* at: unix time, 1 = not known when */

int   achv_keep_has(const char *hash, const char *user);    /* 1 = both, and the second is this player's */
int   achv_keep_has_set(const char *hash);
int   achv_keep_set(const char *hash, const char *body, size_t n);   /* 0 = on the card */
/* All that is unlocked; a time known before is not lost, and what still waits to be sent counts too. */
int   achv_keep_got(const char *hash, const char *user, achv_got_t *v, int n);
void  achv_keep_add(const char *hash, const char *user, unsigned id, long long at);
void  achv_keep_drop(const char *hash);

/* A request as it goes out ("r=achievementsets&..."). */
int   achv_keep_kind(const char *post);                     /* 0 = not one of the three a game starts with */
void  achv_keep_answer(int kind, const char *hash, const char *user, const char *body, size_t n);   /* came from the site: kept */
char *achv_keep_give(int kind, const char *hash, const char *user, const char *token, int points, size_t *n);   /* malloc'd, NULL = not here */
