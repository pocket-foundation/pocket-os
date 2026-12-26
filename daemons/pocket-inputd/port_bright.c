/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd port backlight steps (see port_bright.h). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "port_bright.h"

#include <fcntl.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define LCDBL "/sys/class/disp/disp/attr/lcdbl"
#define DISP_LCD_SET_BRIGHTNESS 0x102
#define DISP_LCD_GET_BRIGHTNESS 0x103
#define RAW_MIN 16    /* the panel misbehaves below this (sys_hw.c BL_RAW_MIN) */
#define RAW_MAX 255
#define STEP    24

static long disp(unsigned long cmd, unsigned long val) {
    int fd = open("/dev/disp", O_RDWR | O_CLOEXEC);
    if (fd < 0) return -1;
    unsigned long args[4] = {0, val, 0, 0};
    long rc = ioctl(fd, cmd, args);
    close(fd);
    return rc;
}

void port_bright_step(int dir) {
    int cur = -1, lcdbl = access(LCDBL, W_OK) == 0;
    if (lcdbl) {
        FILE *f = fopen(LCDBL, "r");
        if (f) { if (fscanf(f, "%d", &cur) != 1) cur = -1; fclose(f); }
    } else {
        cur = (int)disp(DISP_LCD_GET_BRIGHTNESS, 0);
    }
    if (cur < 0) return;
    int v = cur + (dir > 0 ? STEP : -STEP);
    if (v < RAW_MIN) v = RAW_MIN;
    if (v > RAW_MAX) v = RAW_MAX;
    if (v == cur) return;
    if (lcdbl) {
        FILE *f = fopen(LCDBL, "w");
        if (f) { fprintf(f, "%d\n", v); fclose(f); }
    } else {
        disp(DISP_LCD_SET_BRIGHTNESS, (unsigned long)v);
    }
}
