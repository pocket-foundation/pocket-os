/* SPDX-License-Identifier: AGPL-3.0-only */
/* The A133P's sound codec and the speaker amplifier (platform.h). */
#define _POSIX_C_SOURCE 200809L
#include "platform/platform.h"
#include "core/sys_hw_priv.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#ifdef __linux__
#include <sound/asound.h>
#include <sys/ioctl.h>
#endif

void plat_amp(int on) { sys_hw_write_file(DEV_SPEAKER_AMP, on ? "1\n" : "0\n"); }
int  plat_amp_is_on(void) { return sys_hw_read_int(DEV_SPEAKER_AMP); }

/* One control of the codec (card 0), as `amixer cset` does it: starting that program held the UI, and
 * with it a running game, for 8 to 12 ms per volume step. It stays as the way out. */
static void mixer_set(const char *name, int value) {
#ifdef __linux__
    static int fd = -2;
    if (fd == -2) fd = open("/dev/snd/controlC0", O_RDWR | O_CLOEXEC);
    struct snd_ctl_elem_value v;
    memset(&v, 0, sizeof(v));
    v.id.iface = SNDRV_CTL_ELEM_IFACE_MIXER;
    snprintf((char *)v.id.name, sizeof(v.id.name), "%s", name);
    v.value.integer.value[0] = value;
    if (fd >= 0 && ioctl(fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &v) >= 0) return;
#endif
    char id[64], val[8];
    snprintf(id, sizeof(id), "name=%s", name);
    snprintf(val, sizeof(val), "%d", value);
    const char *argv[] = {"amixer", "-q", "cset", id, val, NULL};
    sys_hw_run(argv);
}

/* 'digital volume' (0..63) is an ATTENUATOR: 0 = loudest, about 41 = quietest audible step, 63 = maximum
 * attenuation (its TLV dB values are wrong). 1..100 % -> round(41 * (100 - pct) / 99): 100 % -> 0, 1 % -> 41.
 * Refs: spruce oakMOSS maps level 20 -> 0 and 1 -> 41 and mutes with HpSpeaker; muOS sets 'digital volume' 0
 * on tui* boards. Mirrored in S15pocket-audio. */
#define DVOL_QUIETEST 41
#define DVOL_MUTE     63

int plat_codec_step(int pct) { return pct <= 0 ? DVOL_MUTE : (DVOL_QUIETEST * (100 - pct) + 49) / 99; }
void plat_codec_set(int step) { mixer_set("digital volume", step); }
void plat_codec_speaker(int on) { mixer_set("HpSpeaker Switch", on); }
