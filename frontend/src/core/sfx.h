/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* UI sound effects (frontend/assets/sounds, installed to /usr/share/pocketos/sounds).
 *
 * The short clips are decoded once at sfx_init into RAM (mono except notify,
 * silent tails trimmed: about 0.9 MB in all). Playback goes through one SDL
 * audio device on ALSA "default" (dmix, shared with pocket-musicd, libmpv and
 * in-process cores), mixing at most 2 voices. The device is opened on the first
 * sound and closed after 10 s without one, so a silent UI costs no audio thread,
 * no wakeups and no dmix client; the first sound after a pause pays the device
 * open (~10-30 ms), later ones only the dmix period (~21 ms).
 *
 * sfx_play() only queues: sfx_tick() (once per main-loop frame, after render)
 * starts the highest-priority sound of the frame, so a toggle that flips on A
 * replaces the confirm click, and an error toast replaces both. Nothing plays
 * while `blocked` (a game owns audio, or a video plays), at level 0, or with
 * the master volume at 0. Snapshot mode: everything is a no-op. */

typedef enum {
    SFX_NAVIGATE = 0, /* focus moves (D-pad) */
    SFX_CONFIRM,      /* A */
    SFX_BACK,         /* B / shell_back */
    SFX_TOGGLE_ON,
    SFX_TOGGLE_OFF,
    SFX_NOTIFY,       /* info toast */
    SFX_ERROR,        /* error toast */
    SFX_ID_COUNT
} sfx_id_t;

void sfx_init(void);
void sfx_shutdown(void);
void sfx_play(sfx_id_t id);
/* 0 off, 1 subtle (-6 dB), 2 crisp. Persisted as ui_sounds=<0|1|2> (core/prefs.c). */
void sfx_set_level(int level);
int  sfx_get_level(void);
/* Called by kb_toggle(): a toggle that flips in place right after A / left /
 * right (same layout as the previous frame) plays toggle_on / toggle_off. */
void sfx_toggle_seen(int x, int y, int on);
void sfx_tick(int blocked);
/* Early copy of the boot-sound inputs for pocket-boot and S15pocket-audio, which
 * run before the SD card is mounted: /var/lib/pocketos/boot.conf on the rootfs,
 * rewritten only when a value changes (handheld only). Called by core/prefs.c. */
void sfx_boot_mirror(int level, int master_vol);
