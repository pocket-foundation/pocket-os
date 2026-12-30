/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <stddef.h>

/* "Exit and relaunch" handoff to the S99pocketos-ui supervisor (docs/portmaster-integration.md
 * section "Implemented (P1 groundwork)"). Contract:
 *
 *   1. The UI writes  <run>/resume  (key=value, where to come back to) and then, atomically
 *      (tmp + rename),  <run>/launch :
 *          kind=port
 *          script=/roms/ports/Foo.sh
 *          name=Foo
 *   2. The UI exits with LAUNCHER_EXIT_HANDOFF (86).
 *   3. The supervisor runs /usr/libexec/pocketos/pocket-port-run <run>/launch, deletes the
 *      launch file and restarts pocketos-ui with POCKET_RESUME=1.
 *   4. The UI reads <run>/resume (launcher_resume_get) and deletes it (launcher_resume_done).
 *
 * <run> is $POCKET_RUN_DIR, default /run/pocketos. Snapshot mode never writes anything, unless a
 * test gives it a folder of its own (POCKETOS_SNAPSHOT_RUN). */

#define LAUNCHER_EXIT_HANDOFF 86

/* Runtime dir ("/run/pocketos"), created on demand. NULL in snapshot mode or when unwritable. */
const char *launcher_run_dir(void);

/* Writes resume + launch and arms the handoff exit. `resume_kv` is "key=value\n..." text.
 * Returns 0 on success, -1 with a short user-facing reason in `err`. */
int launcher_handoff(const char *kind, const char *script, const char *name,
                     const char *resume_kv, char *err, size_t cap);

/* Non-zero exit code once a handoff is armed (main loop exits and returns it), else 0. */
int launcher_exit_code(void);
void launcher_hold(int on);       /* 1: not yet, the frame that stays on the panel is still being made */
int launcher_exit_ready(void);   /* exit code once the hand-off frame is fully drawn, else 0 */

/* Value of `key` from <run>/resume when started with POCKET_RESUME=1. 0 if found. */
int  launcher_resume_get(const char *key, char *out, size_t cap);
void launcher_resume_done(void);

/* SDL video driver ports use on the Brick Pro (GE8300 fbdev EGL, docs/brick-pro-gpu.md). */
#define LAUNCHER_PORT_VIDEO_DRIVER "mali"

/* 1 when a separate process can draw: <run>/gpu is "1" (S08pocket-gpu loaded the GE8300 kernel
 * driver) AND the shared libSDL2 has the LAUNCHER_PORT_VIDEO_DRIVER backend compiled in; or
 * POCKET_PORTS_FORCE=1 (developer override). Otherwise ports degrade honestly ("needs gpu").
 * Always 0 in snapshot mode unless forced. */
int launcher_port_display_ready(void);
