/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The player's account at retroachievements.org: name, access key and points, on the card in
 * <SD1>/.pocketos/achievements/account. The password is sent once and never kept; the key is never
 * in a backup (pocket-backup). Without an account nothing about achievements is shown anywhere. */
#include <stddef.h>

typedef struct {
    char user[64], token[64];   /* user "" = not signed in */
    int  points;
    int  quiet;                 /* no message while playing */
    int  old;                   /* the site no longer takes the key: sign in again */
} achv_acc_t;

achv_acc_t  achv_acc(void);                     /* a copy; any thread */
void        achv_acc_points(int points);        /* the site says so; saved when it changed */
void        achv_acc_quiet(int quiet);
void        achv_acc_old(void);
void        achv_acc_forget(void);              /* sign out: the file goes, unlocked ones not sent yet stay */
const char *achv_dir(void);                     /* <SD1>/.pocketos/achievements, made on first use */

/* Main thread. Signs in on a worker, which then also sends what waited. 0 = started. */
int         achv_login(const char *user, const char *password);
int         achv_login_busy(void);
int         achv_login_done(char *err, size_t cap);   /* 1 = just finished; err "" = signed in */
void        achv_send_waiting(void);            /* the same worker, for what waits; nothing when nothing does */
