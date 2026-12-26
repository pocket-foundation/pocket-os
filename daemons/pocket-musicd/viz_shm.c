/* SPDX-License-Identifier: AGPL-3.0-only */
/* Reader side of viz_shm.h (linked into pocketos-ui; the daemon writes in viz_tap.c). */
#define _POSIX_C_SOURCE 200809L
#include "viz_shm.h"
#include "music_client.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

const char *viz_shm_path(void) {
    static char p[256];
    if (!p[0]) {
        const char *env = getenv("POCKET_MUSIC_VIZ");
        if (env && env[0]) snprintf(p, sizeof(p), "%s", env);
        else snprintf(p, sizeof(p), "%s.viz", music_sock_path());
    }
    return p;
}

uint32_t viz_shm_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u);
}

static viz_shm_t *g_map;
static uint32_t g_retry_ms;

static viz_shm_t *map_it(void) {
    if (g_map) return g_map;
    uint32_t now = viz_shm_now_ms();
    if (g_retry_ms && (int32_t)(now - g_retry_ms) < 0) return NULL;
    g_retry_ms = now + 2000u;   /* the daemon may not have started yet */
    int fd = open(viz_shm_path(), O_RDWR);
    if (fd < 0) return NULL;
    void *m = mmap(NULL, sizeof(viz_shm_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (m == MAP_FAILED) return NULL;
    if (((viz_shm_t *)m)->magic != VIZ_SHM_MAGIC) { munmap(m, sizeof(viz_shm_t)); return NULL; }
    return g_map = (viz_shm_t *)m;
}

int viz_shm_read(float out[VIZ_SHM_BANDS], float *rms) {
    viz_shm_t *s = map_it();
    if (!s) return 0;
    uint32_t now = viz_shm_now_ms();
    s->want_ms = now;
    for (int tries = 0; tries < 4; ++tries) {
        uint32_t a = s->seq;
        if (a & 1u) continue;
        __sync_synchronize();
        uint32_t at = s->at_ms;
        memcpy(out, s->bands, sizeof(float) * VIZ_SHM_BANDS);
        float r = s->rms;
        __sync_synchronize();
        if (s->seq != a) continue;
        if (rms) *rms = r;
        return (int32_t)(now - at) < 250;
    }
    return 0;
}
