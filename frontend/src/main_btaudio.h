/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Bluetooth audio output, UI side (docs/bluetooth-audio.md). pocket-bt-audio switches
 * ALSA "default" and writes /run/pocketos/audio-out; on a change this moves the open
 * players to the new route (pocket-musicd reopen, libmpv ao-reload), pauses on a
 * disconnect like a headphone unplug, and shows the toast. One stat every 500 ms on
 * the main loop's existing ticks: no thread, no extra wakeups. */
#include "core/screen.h"

void main_btaudio_poll(app_ctx_t *shell);
