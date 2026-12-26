/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* Developer snapshot mode (scripts/snapshot-ui.sh sets POCKETOS_SNAPSHOT).
 * Domains must check this before touching anything outside the configured
 * test roots: no host fallback media roots (/mnt/external2/..., /mnt/ROMS/...),
 * no save / SRAM / state writes, no shell-outs that change the host. The
 * recents file is isolated separately (POCKETOS_RECENTS, core/recents.c). */

#include <stdlib.h>

static inline int dev_snapshot_active(void) {
    const char *p = getenv("POCKETOS_SNAPSHOT");
    return p && p[0];
}
