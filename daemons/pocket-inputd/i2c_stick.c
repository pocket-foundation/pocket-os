/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd — derived in part from MustardOS frontend (GPL-3.0); see NOTICE. */
#include "i2c_stick.h"

#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <math.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

void i2c_stick_cal_default(stick_cal_t *cal) {
    cal->center_x = cal->center_y = 2048;
    cal->min_x = cal->min_y = 2048 - DEV_STICK_TRAVEL;
    cal->max_x = cal->max_y = 2048 + DEV_STICK_TRAVEL;
    cal->deadzone = 140;
    cal->invert_x = cal->invert_y = 1;
}

int i2c_stick_open(const char *dev_path) {
    int fd = open(dev_path, O_RDWR);
    if (fd < 0) return -1;
    ioctl(fd, I2C_TIMEOUT, 5);
    ioctl(fd, I2C_RETRIES, 1);
    return fd;
}

void i2c_stick_close(int fd) {
    if (fd >= 0) close(fd);
}

int i2c_stick_read_raw(int fd, uint8_t addr7, int *out_x, int *out_y) {
    uint8_t reg = DEV_STICK_REG;
    uint8_t data[4] = {0};

    struct i2c_msg msgs[2] = {
        {.addr = addr7, .flags = 0, .len = 1, .buf = &reg},
        {.addr = addr7, .flags = I2C_M_RD, .len = sizeof(data), .buf = data},
    };
    struct i2c_rdwr_ioctl_data xfer = {.msgs = msgs, .nmsgs = 2};

    if (ioctl(fd, I2C_RDWR, &xfer) < 0) return -1;

    int x = (data[0] << 8) | data[1];
    int y = (data[2] << 8) | data[3];
    if (x > (int)STICK_RAW_MAX) x = (int)STICK_RAW_MAX;
    if (y > (int)STICK_RAW_MAX) y = (int)STICK_RAW_MAX;

    *out_x = x;
    *out_y = y;
    return 0;
}

static double axis_norm(int raw, int c, int lo, int hi) {
    int span = raw >= c ? hi - c : c - lo;
    if (span < 256) span = 2047;   /* a broken calibration must not explode the scale */
    return (double)(raw - c) / (double)span;
}

void i2c_stick_scale(int raw_x, int raw_y, const stick_cal_t *cal, int *out_x, int *out_y) {
    double dx = axis_norm(raw_x, cal->center_x, cal->min_x, cal->max_x);
    double dy = axis_norm(raw_y, cal->center_y, cal->min_y, cal->max_y);
    if (cal->invert_x) dx = -dx;
    if (cal->invert_y) dy = -dy;

    double mag = hypot(dx, dy);
    double dz = (double)cal->deadzone / 2047.5;

    if (mag <= dz || dz >= STICK_EDGE) {
        *out_x = 0;
        *out_y = 0;
        return;
    }

    double norm = (mag - dz) / (STICK_EDGE - dz);
    if (norm > 1.0) norm = 1.0;

    double sx = (dx / mag) * norm * 32767.0;
    double sy = (dy / mag) * norm * 32767.0;

    int ix = (int)llround(sx);
    int iy = (int)llround(sy);
    if (ix < -32767) ix = -32767;
    if (ix > 32767)  ix = 32767;
    if (iy < -32767) iy = -32767;
    if (iy > 32767)  iy = 32767;

    *out_x = ix;
    *out_y = iy;
}
