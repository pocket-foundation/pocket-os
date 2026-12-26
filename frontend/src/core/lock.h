/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Lock screen passcode (REQ §4.6, §5.10.1): optional, 4 D-pad presses.
 * Stored only as a salted, iterated hash in settings.conf ("passcode=<salt>:<hash>",
 * core/prefs.c), never the code itself. The code space is small (4^4), so the
 * hash keeps the code out of plain sight; the on-device protection is the
 * 30 s wait after 5 wrong tries (shell/lock_screen.c).
 * Forgotten code (docs/ux/03-system-flows-and-states.md §3.3): remove the
 * passcode= line from .pocketos/settings.conf on the SD card from a computer
 * (or over ssh); the device then unlocks with A alone.
 *
 * Settings (a domain) asks for the set / change / remove flow through
 * lock_pin_setup_request(); the shell owns the lock screen and the pads. */
#include "core/types.h"

#define LOCK_PIN_LEN 4

char lock_pin_symbol(input_action_t act);   /* 'U' 'D' 'L' 'R', 0 = not a passcode button */
int  lock_pin_is_set(void);
int  lock_pin_check(const char code[LOCK_PIN_LEN]);   /* 1 = matches */
int  lock_pin_set(const char code[LOCK_PIN_LEN]);     /* 0 = saved */
void lock_pin_clear(void);

void lock_pin_setup_request(void);   /* settings: open the passcode pad over the current screen */
int  lock_pin_setup_take(void);      /* shell: 1 once per request */
