/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd — derived in part from MustardOS frontend (GPL-3.0); see NOTICE. */
#pragma once

#include <stdint.h>

#include "device.h"   /* DEV_STICK_*: devices/<device>/device.conf */

#define STICK_RAW_MAX 0x0FFFu
/* DEV_STICK_TRAVEL: real travel either side of centre (Brick Pro: ~900..1000 raw, measured
 * 2026-12-07), not the full 0..4095 of the 12-bit reading. */
/* Full deflection at 94 % of the calibrated travel: the extremes seen while
 * calibrating are rarely reached again, so without it 100 % never comes. */
#define STICK_EDGE 0.94

/* Per-unit calibration (sticks.conf, settings > controls > calibrate sticks).
 * Defaults: centre 2048, range centre +- DEV_STICK_TRAVEL, radial
 * deadzone 140 raw units. */
typedef struct {
    int center_x;
    int center_y;
    int min_x, max_x;   /* raw extremes seen while calibrating */
    int min_y, max_y;
    int deadzone;  /* raw units (0..2048), default 140 */
    int invert_x;
    int invert_y;
} stick_cal_t;

void i2c_stick_cal_default(stick_cal_t *cal);
int  i2c_stick_open(const char *dev_path);
void i2c_stick_close(int fd);
int  i2c_stick_read_raw(int fd, uint8_t addr7, int *out_x, int *out_y);
/* Raw -> -32767..32767. Each half-axis is scaled by its own span (centre to
 * min / max), then the radial deadzone is applied; with the defaults this is
 * the old symmetric 2047-span mapping. */
void i2c_stick_scale(int raw_x, int raw_y, const stick_cal_t *cal, int *out_x, int *out_y);
