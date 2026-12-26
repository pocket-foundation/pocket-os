/* SPDX-License-Identifier: AGPL-3.0-only */
/* Reads the Hall sticks over I2C for the calibration page (platform.h). The same read as pocket-inputd;
 * each I2C_RDWR is one locked bus transaction, so both can share the bus. */
#define _POSIX_C_SOURCE 200809L
#include "platform/platform.h"

#include <fcntl.h>
#ifdef __linux__
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <sys/ioctl.h>
#endif

#if defined(__linux__) && defined(DEV_STICK_I2C)
int plat_stick_open(void) { return open(DEV_STICK_I2C, O_RDWR | O_CLOEXEC); }

int plat_stick_read(int fd, int right, int *x, int *y) {
    unsigned short addr = right ? DEV_STICK_ADDR_R : DEV_STICK_ADDR_L;
    unsigned char reg = DEV_STICK_REG, d[4] = {0};
    struct i2c_msg m[2] = {{addr, 0, 1, &reg}, {addr, I2C_M_RD, 4, d}};
    struct i2c_rdwr_ioctl_data x2 = {m, 2};
    if (fd < 0 || ioctl(fd, I2C_RDWR, &x2) < 0) return -1;
    *x = (d[0] << 8) | d[1];
    *y = (d[2] << 8) | d[3];
    return 0;
}
#else   /* the desktop preview, or a handheld without such sticks */
int plat_stick_open(void) { return -1; }
int plat_stick_read(int fd, int right, int *x, int *y) { (void)fd; (void)right; (void)x; (void)y; return -1; }
#endif
