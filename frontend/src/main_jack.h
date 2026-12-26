/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Headphone jack, UI side. pocket-inputd routes the audio (pocket-audio-route) and
 * pauses pocket-musicd on unplug; the UI pauses a playing video and shows a toast.
 * Reads the codec's SW_HEADPHONE_INSERT input device without blocking once per
 * main-loop pass: no extra wakeups, no polling thread. Handheld only. */
#include "core/screen.h"

/* Also runs main_btaudio_poll() (bluetooth audio route, main_btaudio.h). */
void main_jack_poll(app_ctx_t *shell);
/* The jack's evdev fd for the idle wait's poll() (main_wait.c); -1 none / not opened yet. */
int  main_jack_fd(void);
