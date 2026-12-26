/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Power key (evdev KEY_POWER: tap = sleep, hold 1.2 s = power dialog) and the
 * low-battery toasts / clean auto-shutdown. Handheld only; no-ops elsewhere. */
#include "core/screen.h"

int  main_power_open(void);                          /* evdev fd with KEY_POWER, -1 none */
void main_power_poll(int fd, app_ctx_t *shell);      /* every loop pass */
/* While the key is held: ms until the long press fires (the wait must not
 * sleep past it); -1 when not held. */
int  main_power_wait_ms(void);
void main_power_battery(app_ctx_t *shell);           /* every loop pass */
