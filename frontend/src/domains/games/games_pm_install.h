/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <stddef.h>

/* Background (non-blocking) PortMaster installer. Runs pocket-portmaster-install in its own
 * session and polls the key=value status file it writes; the UI never blocks on the network.
 * Never starts in snapshot mode (dev_snapshot_active()). */

typedef enum {
    PMI_IDLE = 0,     /* nothing started (or status file gone) */
    PMI_RUNNING,
    PMI_DONE,
    PMI_ERROR,
} pmi_state_t;

typedef struct {
    pmi_state_t state;
    char        phase[24];   /* connecting, downloading, verifying, extracting, installing, cancelled */
    int         pct;         /* 0..100 */
    long long   bytes, total;
    char        msg[160];    /* short lowercase line from the installer */
} pmi_status_t;

/* Starts the installer into `ports_dir`. 0 on success, else -1 + reason in `err`. */
int  pm_install_start(const char *ports_dir, char *err, size_t cap);
/* Current status (re-reads the status file at most 4x a second, reaps the child). */
const pmi_status_t *pm_install_status(void);
int  pm_install_running(void);
/* SIGTERM to the installer's process group (it deletes the partial download). */
void pm_install_cancel(void);
/* Forgets a finished/failed run so the empty state shows its idle copy again. */
void pm_install_clear(void);
