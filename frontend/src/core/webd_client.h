/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* Client for the LAN Web Companion daemon (daemons/pocket-webd, protocol in
 * docs/web-companion.md). Everything is non-blocking for the UI: socket I/O
 * runs on one SDL worker thread, results are cached behind a mutex.
 *
 * Polling policy: STATUS is polled every 1 s while a companion UI called
 * webd_interest() in the last 2 s, every 3 s while the companion is enabled
 * (so pairing toasts work anywhere), and not at all otherwise (one probe at
 * startup). Snapshot mode (core/dev_mode.h) never sends commands; set
 * POCKETOS_FAKE_WEBD_STATUS=<json file> to feed a canned STATUS instead. */

#define WEBD_MAX_SESSIONS 8
#define WEBD_MAX_UPLOADS  4
#define WEBD_QR_MAX       45

typedef struct { char id[16], label[48], ip[24]; long long last_seen; } webd_session_t;   /* last_seen: unix s */
typedef struct { char name[64], root[12]; long long bytes, total; } webd_upload_t;

typedef struct {
    int  reachable;           /* daemon answered the last STATUS */
    int  enabled;             /* user intent */
    char state[16];           /* off | on | no_network | port_busy | error */
    char error[48];
    char url[64], ip[24];
    int  port;
    char pin[8];
    char qr_url[128];
    int  qr_size;             /* 0 = none */
    char qr[WEBD_QR_MAX][WEBD_QR_MAX + 1];
    int  qr_expires_in;
    int  paired_sessions, nsessions;
    webd_session_t sessions[WEBD_MAX_SESSIONS];
    int  pair_seq;
    int  uploads_active, nuploads;
    webd_upload_t uploads[WEBD_MAX_UPLOADS];
    int  busy;                /* a companion operation is in progress: open request or
                                 * transfer, upload, or a non-polling API call in the last
                                 * 30 s (docs/web-companion.md "device power") */
    int  active_requests;     /* requests / response streams open right now */
    unsigned qr_gen;          /* bumps whenever qr_url changes: rebuild textures */
} webd_status_t;

/* Parse one STATUS line (exposed for tests); returns 0 on success. */
int  webd_parse_status(const char *json, webd_status_t *out);

/* A companion UI is visible this frame: keeps 1 s polling alive. */
void webd_interest(void);
/* Call once per frame from the shell: starts the worker lazily. */
void webd_frame(void);
/* Copy the cached status. */
void webd_get(webd_status_t *out);
/* Queue ENABLE / DISABLE / NEWPIN / REVOKE_ALL / RETRY / "REVOKE <id>"; a
 * fresh STATUS follows immediately. Returns 0 if queued, -1 if refused
 * (snapshot mode, queue full). */
int  webd_command(const char *cmd);
/* Send one command now on the calling thread and wait for the reply, at most
 * timeout_ms (used for "SLEEPING <reason>" right before suspend, so the note
 * reaches the browsers before Wi-Fi goes down). 0 = daemon answered OK. */
int  webd_command_sync(const char *cmd, int timeout_ms);
/* Cached "busy" (see webd_status_t.busy) without copying the whole status. */
int  webd_busy(void);
/* Number of successful pairings seen since the last call (daemon pair_seq
 * increases). The first STATUS only sets the baseline. */
int  webd_take_new_pairs(void);
