/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The memory of the running game as retroachievements.org counts its addresses. Some emulators hand
 * over a map of it, others only a few blocks; the site's library makes one row of either. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool     achv_mem_env(unsigned cmd, void *data);   /* keeps a copy of the map the core sends */
int      achv_mem_open(uint32_t console, void *(*mem)(unsigned), size_t (*size)(unsigned));   /* 0 = nothing there (yet) */
uint32_t achv_mem_read(uint32_t address, uint8_t *buf, uint32_t n);   /* how many bytes it gave */
void     achv_mem_close(void);                     /* the core goes: nothing of it is touched again */
