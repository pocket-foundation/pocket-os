/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Shows framebuffer pages at the vblank, one after the other, on a small thread of its own
 * (fbdev.c "Buffer protocol"): FBIOPAN_DISPLAY returns at the vblank that shows the page. */

#define FBPAN_QUEUE 4   /* pages that can wait for their vblank */

/* rows per page; the number of rows of the virtual screen comes back (0 = cannot pan). */
unsigned fbpan_open(int fd, int rows);
void fbpan_thread(void);             /* pan on the thread from now on, else the caller waits for the vblank */
int  fbpan_threaded(void);
int  fbpan_front(void);              /* the page on screen */
/* Wait until at most `left` pages are queued; returns a page that is neither on screen nor queued. */
int  fbpan_wait(int left);
int  fbpan_gpu_late(void);           /* since the last call: the gpu finished a page after the vblank it was meant for */
/* Queue a page; ready(arg) runs on the thread first (NULL = the page is finished). w > 0: only its
 * top left w x h pixels, which the display engine enlarges to the whole panel as it scans them out
 * (it scales whatever part a pan names; the next pan names its own, so nothing has to be undone). */
void fbpan_queue(int page, int w, int h, void (*ready)(void *), void *arg);
void fbpan_close(void);              /* waits for all, leaves page 0 on screen */
