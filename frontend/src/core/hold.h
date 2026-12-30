/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Hold gestures ("hold A for 2 s"). Input actions only carry the press; the
 * main loop reports every button release here (main_idle_release), so a screen
 * that saw a press can tell whether that button is still down: it is held for
 * as long as hold_releases() has not changed since the press. Any release ends
 * a hold, which is what a "keep holding" gesture wants anyway. */
void     hold_note_release(void);
unsigned hold_releases(void);
/* A hold that must last exactly as long as one key (fast forward, rewind):
 * the pocket-inputd pad's own state of raw button `btn` (main_input.c table),
 * 1 down / 0 up; -1 when there is no pocket-inputd pad (desktop, snapshot), so
 * the caller falls back to hold_releases(). */
int      hold_pad_button(int btn);
/* F1 (1) and F2 (2) that have a job of their own in Settings > Buttons > Shortcuts: turbo keeps off them. */
void     hold_fkeys_busy_set(unsigned mask);
unsigned hold_fkeys_busy(void);
