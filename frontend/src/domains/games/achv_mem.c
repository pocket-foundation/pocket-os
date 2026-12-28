/* SPDX-License-Identifier: AGPL-3.0-only */
/* Reading the running game's memory for its achievements (achv_mem.h). The only file of ours that uses
 * the full libretro.h: it can't stand beside retroarch_abi.h. */
#include "domains/games/achv_mem.h"
#include "libretro.h"
#include "rc_libretro.h"

#include <string.h>

#define MAX_DESC 64

static struct retro_memory_descriptor g_d[MAX_DESC];
static struct retro_memory_map        g_map = {g_d, 0};
static rc_libretro_memory_regions_t   g_reg;
static int       g_open;
static uint32_t  g_con;
static void   *(*g_mem)(unsigned);
static size_t  (*g_size)(unsigned);

static void block(uint32_t id, rc_libretro_core_memory_info_t *i) {
    i->data = g_mem ? g_mem(id) : NULL;
    i->size = i->data && g_size ? g_size(id) : 0;
}

bool achv_mem_env(unsigned cmd, void *data) {
    if (cmd == RETRO_ENVIRONMENT_SET_SUPPORT_ACHIEVEMENTS) return true;
    if (cmd != RETRO_ENVIRONMENT_SET_MEMORY_MAPS) return false;
    const struct retro_memory_map *m = data;
    if (!m || !m->descriptors) return false;
    g_map.num_descriptors = m->num_descriptors > MAX_DESC ? MAX_DESC : m->num_descriptors;
    memcpy(g_d, m->descriptors, g_map.num_descriptors * sizeof(g_d[0]));
    if (g_open) g_open = rc_libretro_memory_init(&g_reg, &g_map, block, g_con);   /* it moved something */
    return true;
}

int achv_mem_open(uint32_t con, void *(*mem)(unsigned), size_t (*size)(unsigned)) {
    g_con = con; g_mem = mem; g_size = size;
    return g_open = rc_libretro_memory_init(&g_reg, &g_map, block, con);
}

uint32_t achv_mem_read(uint32_t a, uint8_t *buf, uint32_t n) { return g_open ? rc_libretro_memory_read(&g_reg, a, buf, n) : 0; }

void achv_mem_close(void) {
    rc_libretro_memory_destroy(&g_reg);
    g_map.num_descriptors = 0;
    g_open = 0; g_mem = NULL; g_size = NULL;
}
