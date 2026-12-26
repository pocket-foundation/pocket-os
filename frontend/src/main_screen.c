/* SPDX-License-Identifier: AGPL-3.0-only */
/* The screen check of a new system on trial: LCD output on, backlight on, a 32-bit
 * framebuffer with a picture in it. Without it a system that runs well but shows nothing
 * would be kept, and nobody could go back. Only clear facts count: what can't be read is
 * fine, and so is a screen the person switched off. Never on normal starts. */
#include "main_screen.h"
#include "core/sys_hw.h"
#include "platform/platform.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define FIRST_MS 8000u    /* the boot animation has handed over */
#define LAST_MS  20000u   /* report_ready() */
#define FAILS    8        /* lit looks, a second apart, all of them dark */

int main_screen_picture(const uint32_t *px, long n) {
    long clear = 0, same = 0;
    for (long i = 0; i < n; ++i) {
        clear += (px[i] >> 24) == 0;
        same += (px[i] & 0xFFFFFFu) == (px[0] & 0xFFFFFFu);
    }
    return n <= 0 || (same < n && clear < n - n / 10);
}

static const char *fault(void) {
    if (plat_lcd_output_is_on() == 0) return "lcd output off";
    if (plat_lcd_level_now() == 0) return "backlight off";
    uint32_t *px = NULL;
    long n = 0;
    int bpp = plat_fb_page(&px, &n);
    const char *why = bpp > 0 && bpp != 32 ? "framebuffer not 32 bit"
                    : px && !main_screen_picture(px, n) ? "no picture" : NULL;
    free(px);
    return why;
}

int main_screen_ok(int screen_off) {
    static int trial = -1, fine, bad;
    static Uint32 next;
    if (trial < 0) trial = access("/boot/pocket-boot-try", F_OK) == 0;
    if (!trial || fine) return 1;
    Uint32 now = SDL_GetTicks();
    if (now < FIRST_MS || now < next) return 0;
    next = now + 1000u;
    const char *why = screen_off ? NULL : fault();
    if (!screen_off && !why) { fine = 1; return 1; }
    if (why) ++bad;
    if (now < LAST_MS) return 0;
    if (screen_off && !bad) { fine = 1; return 1; }   /* switched off by hand before we could look */
    if (bad < FAILS) return 0;
    if (bad == FAILS || bad % 30 == 0) {   /* again should the restart not come */
        fprintf(stderr, "[PocketOS] trial start: %s, restarting\n", why ? why : "screen dark");
        FILE *f = fopen("/var/lib/pocketos/screen-fault", "w");   /* for whoever looks into it */
        if (f) { fprintf(f, "%s\n", why ? why : "screen dark"); fclose(f); }
        sys_hw_reboot();
    }
    return 0;
}
