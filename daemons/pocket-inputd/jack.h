/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd headphone jack: watches the codec's "Audio Jack" evdev node
 * (SW_HEADPHONE_INSERT) and runs the audio route helper on a change. */
#pragma once

/* Find the jack input device and read its state. Returns the fd (O_NONBLOCK), or -1. */
int jack_open(void);

/* Current state: 1 = headphones in, 0 = out, -1 = no jack device. */
int jack_state(void);

/* Drain pending events from the fd (call when poll() reports it readable). */
void jack_read(void);

/* Call after jack_read() and when its deadline expires: once the state has been
 * stable for the debounce time, runs /usr/libexec/pocketos/pocket-audio-route
 * headphones | speaker --pause. Returns ms until it must run again, or -1. */
long jack_tick(void);

/* Headset buttons on the same device (KEY_VOLUMEUP / KEY_VOLUMEDOWN / KEY_MEDIA):
 * 1 while held. main.c merges them into the pad's VOL keys and KEY_MEDIA. */
enum { JACK_KEY_VOLUP = 0, JACK_KEY_VOLDN, JACK_KEY_MEDIA, JACK_KEY_COUNT };
int jack_key(int k);

void jack_close(void);

/* CLI for the init script: print 1 / 0 for the current state. Returns 0, or 2 if
 * the device is missing. */
int jack_print_state(void);
