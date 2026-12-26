/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Speaker amplifier off while the screen is off and nothing plays. Handheld only.
 * The flag file tells pocket-musicd (audio_engine.c) to bring it back when music
 * starts without the UI, e.g. from the companion page. */
#define SYS_AMP_FLAG "/run/pocketos/amp-rest"

void sys_amp_rest(int on);    /* call every frame: acts on a change only */
void sys_amp_recover(void);   /* start-up: an earlier UI ended while it was off */
void sys_amp_awake(void);     /* the caller has just set the amplifier itself (resume) */
