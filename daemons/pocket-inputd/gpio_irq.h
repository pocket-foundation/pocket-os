/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd GPIO edge interrupts through the GPIO character device
 * (/dev/gpiochipN labelled "pio", line events, Linux >= 4.8). A button whose
 * pin can raise an interrupt costs no wakeups while untouched: its event fd
 * sits in the main loop's poll(). Pins that refuse an interrupt are read from the mmap'd PIO
 * registers on the loop's adaptive poll tick instead (sunxi_gpio.c). */
#pragma once

/* Open the chip. Returns 0, or -1 (then every request fails). */
int  gpio_irq_open(void);
void gpio_irq_close(void);
/* Request both-edge events on one pin (chip offset = sunxi pin number on
 * the "pio" chip). Returns a non-blocking event fd, or -1. */
int  gpio_irq_request(unsigned pin);
/* Current level of a requested line through the driver: 0 / 1, or -1. */
int  gpio_irq_value(int fd);
/* Drain pending events. Sets *fell / *rose when such an edge was queued
 * (a tap shorter than one loop pass shows up as both). Returns the count. */
int  gpio_irq_drain(int fd, int *fell, int *rose);
