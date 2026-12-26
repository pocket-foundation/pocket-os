/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd — derived in part from MustardOS frontend (GPL-3.0); see NOTICE. */
#define _GNU_SOURCE
#include "sunxi_gpio.h"

#include <fcntl.h>
#include <stddef.h>
#include <sys/mman.h>
#include <unistd.h>

#define SUNXI_PIO_PHYS_BASE    0x0300B000u
#define SUNXI_PIO_LM_PHYS_BASE 0x07022000u
#define SUNXI_BANK_STRIDE      0x24u
#define OFF_CFG0               0x00u
#define OFF_DAT                0x10u

static size_t            g_map_len = 0;
static void             *g_map0    = NULL;
static void             *g_map1    = NULL;
static volatile uint8_t *g_pio     = NULL;
static volatile uint8_t *g_pio_lm  = NULL;

static int map_region(uint32_t phys, void **out_map, volatile uint8_t **out_base) {
    long pagesz = sysconf(_SC_PAGESIZE);
    if (pagesz <= 0) return -1;

    g_map_len = (size_t)pagesz * 2u;
    uint32_t mask = ~(uint32_t)(pagesz - 1);
    uint32_t start = phys & mask;
    uint32_t offset = phys & ~mask;

    int fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (fd < 0) return -1;

    void *m = mmap(NULL, g_map_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, start);
    close(fd);
    if (m == MAP_FAILED) return -1;

    *out_map = m;
    *out_base = (volatile uint8_t *)m + offset;
    return 0;
}

int sunxi_gpio_init(void) {
    if (g_pio || g_pio_lm) return -1;
    if (map_region(SUNXI_PIO_PHYS_BASE, &g_map0, &g_pio) < 0) return -1;
    if (map_region(SUNXI_PIO_LM_PHYS_BASE, &g_map1, &g_pio_lm) < 0) {
        sunxi_gpio_close();
        return -1;
    }
    return 0;
}

void sunxi_gpio_close(void) {
    if (g_map0 && g_map_len) munmap(g_map0, g_map_len);
    if (g_map1 && g_map_len) munmap(g_map1, g_map_len);
    g_map0 = g_map1 = NULL;
    g_pio = g_pio_lm = NULL;
    g_map_len = 0;
}

static inline volatile uint8_t *bank_base(uint32_t pin) {
    if (!g_pio) return NULL;
    uint32_t bank = pin >> 5;
    if (bank == 11u) return g_pio_lm;
    return g_pio + (size_t)bank * SUNXI_BANK_STRIDE;
}

int sunxi_gpio_set_cfg(uint32_t pin, uint32_t mode) {
    volatile uint8_t *b = bank_base(pin);
    if (!b) return -1;
    uint32_t idx = (pin & 0x1Fu) >> 3;
    uint32_t off = ((pin & 0x1Fu) & 0x7u) << 2;
    volatile uint32_t *reg = (volatile uint32_t *)(b + OFF_CFG0 + idx * 4u);
    uint32_t v = *reg;
    v &= ~(0xFu << off);
    v |= ((mode & 0xFu) << off);
    *reg = v;
    return 0;
}

int sunxi_gpio_read(uint32_t pin) {
    volatile uint8_t *b = bank_base(pin);
    if (!b) return -1;
    volatile uint32_t *dat = (volatile uint32_t *)(b + OFF_DAT);
    return (int)((*dat >> (pin & 0x1Fu)) & 0x1u);
}
