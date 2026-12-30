/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The GPU for cores that draw with OpenGL ES (PPSSPP). The core draws into an
 * off-screen picture of its own size. During play the GPU puts it on the screen itself
 * (retroarch_show.h); for everything else (looks, drawer, screenshots, thumbnails) it
 * is read back and goes the way of every other core's picture. No window:
 * the screen stays with the ui. libEGL / libGLESv2 are opened only when a core asks,
 * so the ui itself does not need them. All calls on the thread that runs the core. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The environment calls about hardware rendering: -1 = not one of them, else the answer. */
int  ra_hw_env(unsigned cmd, void *data);
/* After retro_load_game: the picture (its largest size) and the core's context_reset. 0 = ok. */
int  ra_hw_begin(unsigned max_w, unsigned max_h);
/* The core changed its picture size (SET_SYSTEM_AV_INFO). */
void ra_hw_resize(unsigned max_w, unsigned max_h);
int  ra_hw_on(void);   /* the running core draws with the gpu */
/* The frame the core just drew, XRGB8888, top row first, w * 4 bytes a row; NULL = none.
 * Valid until the next call. While frames follow each other it is the one before, so that
 * the core never waits for the gpu. */
const uint32_t *ra_hw_read(unsigned w, unsigned h);
/* Instead of reading it: keep the frame the core just drew as it is, for the screen. */
void ra_hw_keep(unsigned w, unsigned h);
typedef struct { unsigned tex, w, h, tw, th; int bottom_up, page; } ra_hw_pic_t;   /* w x h of a tw x th texture; page: one of ra_hw_into() */
int  ra_hw_kept(ra_hw_pic_t *pic);           /* 0 = none */
/* The core draws into this texture next (as large as ra_hw_size() says), 0 = into a picture of our own again. 0 = ok. */
int  ra_hw_into(unsigned tex);
int  ra_hw_top_down(void);                   /* the core's first row is the top one: only then may it draw into a page */
void ra_hw_size(int *w, int *h);             /* the largest picture of the core, 0 = none yet */
const uint32_t *ra_hw_read_kept(void);       /* that frame's pixels after all (waits for them) */
/* Run fn(arg) on the thread with the second context (it shares textures and programs, not framebuffer
 * objects), once the gpu has all that the core drew so far. Waits only for the job before. */
void ra_hw_job(void (*fn)(void *), void *arg);
void ra_hw_job_done(void);       /* wait until it has run */
void *ra_hw_proc(const char *name);          /* a function of the driver, NULL = missing */
void ra_hw_context_gone(void);   /* before retro_unload_game */
void ra_hw_end(void);            /* after retro_deinit */
