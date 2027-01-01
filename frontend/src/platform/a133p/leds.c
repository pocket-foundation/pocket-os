/* SPDX-License-Identifier: AGPL-3.0-only */
/* The lights, one picture at a time, for "Check the controls" (platform.h). Everything else about them is
 * /usr/libexec/pocketos/pocket-led, which also says which light is which and in what order its bytes go. */
#define _POSIX_C_SOURCE 200809L
#include "platform/platform.h"

#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

void plat_leds_frame(const unsigned rgb[PLAT_LEDS]) {
#if defined(__linux__) && defined(DEV_LEDS)
    static const signed char ZONE[23] = {-1, -1, -1, -1, -1, -1, -1, -1, PLAT_LED_F2, PLAT_LED_F1, PLAT_LED_L, PLAT_LED_L, PLAT_LED_L, PLAT_LED_L,
        PLAT_LED_R, PLAT_LED_R, PLAT_LED_R, PLAT_LED_R, PLAT_LED_SHL, PLAT_LED_SHL, PLAT_LED_SHR, PLAT_LED_SHR, -1};
    char b[23 * 7 + 1];
    for (int i = 0; i < 23; ++i) {
        unsigned c = ZONE[i] < 0 ? 0 : rgb[ZONE[i]] & 0xFFFFFFu;
        if (i >= 10 && i <= 17) c = (c & 0xFFu) | (c >> 8 & 0xFF00u) | (c << 8 & 0xFF0000u);   /* the rings take green first */
        snprintf(b + i * 7, 8, "%06X ", c);
    }
    int fd = open(DEV_LEDS "/frame_hex", O_WRONLY | O_CLOEXEC);
    if (fd < 0) return;
    if (write(fd, b, sizeof(b) - 1) < 0) { /* the next one follows */ }
    close(fd);
#else
    (void)rgb;
#endif
}
