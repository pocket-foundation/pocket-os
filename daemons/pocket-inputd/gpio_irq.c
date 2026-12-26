/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd GPIO edge interrupts (see gpio_irq.h). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "gpio_irq.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/gpio.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static int g_chip = -1;

/* The main PIO (banks PA..PH, sunxi pins 0..319) is the chip labelled "pio";
 * on the Brick Pro that is /dev/gpiochip1 (gpiochip0 is r_pio, bank PL). */
int gpio_irq_open(void) {
    if (g_chip >= 0) return 0;
    for (int i = 0; i < 4 && g_chip < 0; ++i) {
        char p[32];
        snprintf(p, sizeof(p), "/dev/gpiochip%d", i);
        int fd = open(p, O_RDONLY | O_CLOEXEC);
        if (fd < 0) continue;
        struct gpiochip_info ci;
        memset(&ci, 0, sizeof(ci));
        if (ioctl(fd, GPIO_GET_CHIPINFO_IOCTL, &ci) == 0 && strcmp(ci.label, "pio") == 0 && ci.lines >= 256) g_chip = fd;
        else close(fd);
    }
    if (g_chip < 0) fprintf(stderr, "pocket-inputd: no \"pio\" GPIO chip device\n");
    return g_chip >= 0 ? 0 : -1;
}

void gpio_irq_close(void) {
    if (g_chip >= 0) close(g_chip);
    g_chip = -1;
}

int gpio_irq_request(unsigned pin) {
    if (g_chip < 0) return -1;
    struct gpioevent_request req;
    memset(&req, 0, sizeof(req));
    req.lineoffset = pin;
    req.handleflags = GPIOHANDLE_REQUEST_INPUT;
    req.eventflags = GPIOEVENT_REQUEST_BOTH_EDGES;
    snprintf(req.consumer_label, sizeof(req.consumer_label), "pocket-inputd");
    if (ioctl(g_chip, GPIO_GET_LINEEVENT_IOCTL, &req) < 0 || req.fd < 0) {
        fprintf(stderr, "pocket-inputd: pin %u: no edge interrupt (%s), polled\n", pin, strerror(errno));
        return -1;
    }
    int fl = fcntl(req.fd, F_GETFL);
    if (fl < 0 || fcntl(req.fd, F_SETFL, fl | O_NONBLOCK) < 0) {
        close(req.fd);
        return -1;
    }
    return req.fd;
}

int gpio_irq_value(int fd) {
    struct gpiohandle_data d;
    memset(&d, 0, sizeof(d));
    if (fd < 0 || ioctl(fd, GPIOHANDLE_GET_LINE_VALUES_IOCTL, &d) < 0) return -1;
    return d.values[0] ? 1 : 0;
}

int gpio_irq_drain(int fd, int *fell, int *rose) {
    struct gpioevent_data ev[8];
    int n = 0;
    ssize_t r;
    while ((r = read(fd, ev, sizeof(ev))) >= (ssize_t)sizeof(ev[0])) {
        for (size_t i = 0; i < (size_t)r / sizeof(ev[0]); ++i, ++n) {
            if (ev[i].id == GPIOEVENT_EVENT_FALLING_EDGE) *fell = 1;
            else if (ev[i].id == GPIOEVENT_EVENT_RISING_EDGE) *rose = 1;
        }
    }
    return n;
}
