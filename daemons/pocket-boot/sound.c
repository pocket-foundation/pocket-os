/* SPDX-License-Identifier: AGPL-3.0-only */
#define _GNU_SOURCE
#include "sound.h"

#include <alsa/asoundlib.h>
#include <fcntl.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define BOOT_MIRROR "/var/lib/pocketos/boot.conf"   /* written by pocketos-ui (core/sys_hw.c) */
#define SD_PREFS    "/mnt/SD1/.pocketos/settings.conf"

static int read_prefs(const char *path, int *level, int *vol) {
    FILE *fp = fopen(path, "r");
    if (!fp) return -1;
    char line[96];
    int v;
    while (fgets(line, sizeof(line), fp)) {
        if (sscanf(line, "ui_sounds=%d", &v) == 1) *level = v;
        else if (sscanf(line, "master_vol=%d", &v) == 1) *vol = v;
    }
    fclose(fp);
    return 0;
}

void sound_prefs(int *level, int *master_vol) {
    *level = 1;
    *master_vol = 80;
    if (read_prefs(BOOT_MIRROR, level, master_vol) != 0) read_prefs(SD_PREFS, level, master_vol);
    if (*level < 0 || *level > 2) *level = 1;
    if (*master_vol < 0) *master_vol = 0;
}

static void wait_marker(const char *marker) {
    if (!marker) return;
    for (int i = 0; i < 80 && access(marker, F_OK) != 0; ++i) {
        struct timespec ts = {0, 10 * 1000000L};
        nanosleep(&ts, NULL);
    }
}

/* Minimal RIFF walk: 16-bit PCM only. */
static const int16_t *wav_data(const uint8_t *m, size_t len, int *ch, int *rate, size_t *frames) {
    if (len < 12 || memcmp(m, "RIFF", 4) != 0 || memcmp(m + 8, "WAVE", 4) != 0) return NULL;
    size_t p = 12;
    int fmt_ok = 0;
    while (p + 8 <= len) {
        uint32_t sz = m[p + 4] | m[p + 5] << 8 | m[p + 6] << 16 | (uint32_t)m[p + 7] << 24;
        const uint8_t *d = m + p + 8;
        if (memcmp(m + p, "fmt ", 4) == 0 && sz >= 16 && p + 8 + 16 <= len) {
            *ch = d[2] | d[3] << 8;
            *rate = (int)(d[4] | d[5] << 8 | d[6] << 16 | (uint32_t)d[7] << 24);
            fmt_ok = (d[0] | d[1] << 8) == 1 && (d[14] | d[15] << 8) == 16 && *ch >= 1 && *ch <= 2;
        } else if (memcmp(m + p, "data", 4) == 0 && fmt_ok) {
            size_t avail = len - (p + 8);
            if (sz > avail) sz = (uint32_t)avail;
            *frames = sz / (size_t)(2 * *ch);
            return (const int16_t *)d;
        }
        p += 8 + sz + (sz & 1);
    }
    return NULL;
}

static void play_child(const char *wav, double gain, const char *marker, int report_fd) {
    int fd = open(wav, O_RDONLY | O_CLOEXEC);
    struct stat st;
    if (fd < 0 || fstat(fd, &st) != 0 || st.st_size < 44) _exit(1);
    const uint8_t *m = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (m == MAP_FAILED) _exit(1);
    int ch = 0, rate = 0;
    size_t frames = 0;
    const int16_t *pcm = wav_data(m, (size_t)st.st_size, &ch, &rate, &frames);
    if (!pcm || !frames) _exit(1);

    wait_marker(marker);
    snd_pcm_t *h = NULL;
    if (snd_pcm_open(&h, "default", SND_PCM_STREAM_PLAYBACK, 0) < 0) _exit(1);
    if (snd_pcm_set_params(h, SND_PCM_FORMAT_S16_LE, SND_PCM_ACCESS_RW_INTERLEAVED,
                           (unsigned)ch, (unsigned)rate, 1, 100000) < 0) _exit(1);
    char ok = 1;
    signal(SIGPIPE, SIG_IGN);   /* the parent may have stopped waiting: play anyway */
    if (write(report_fd, &ok, 1) != 1) { /* the animation runs on its own */ }
    close(report_fd);

    int g = (int)(gain * 32768.0 + 0.5);
    int16_t buf[1024 * 2];
    size_t pos = 0;
    while (pos < frames) {
        size_t n = frames - pos > 1024 ? 1024 : frames - pos;
        const int16_t *src = pcm + pos * (size_t)ch;
        for (size_t i = 0; i < n * (size_t)ch; ++i) buf[i] = (int16_t)((src[i] * g) >> 15);
        snd_pcm_sframes_t w = snd_pcm_writei(h, buf, n);
        if (w < 0) w = snd_pcm_recover(h, (int)w, 1) < 0 ? -1 : 0;
        if (w < 0) break;
        pos += (size_t)w;
    }
    snd_pcm_drain(h);
    snd_pcm_close(h);
    _exit(0);
}

int sound_start(const char *wav, double gain, const char *marker) {
    int pfd[2];
    if (pipe2(pfd, O_CLOEXEC) != 0) return -1;
    pid_t pid = fork();
    if (pid < 0) { close(pfd[0]); close(pfd[1]); return -1; }
    if (pid == 0) {
        close(pfd[0]);
        setsid();   /* survives the animation process; reaped by init */
        play_child(wav, gain, marker, pfd[1]);
    }
    close(pfd[1]);
    struct pollfd p = {pfd[0], POLLIN, 0};
    char ok = 0;
    int rc = -1;
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    long end = ts.tv_sec * 1000L + ts.tv_nsec / 1000000L + 1000, left = 1000;
    int pr;
    while ((pr = poll(&p, 1, (int)left)) < 0 && errno == EINTR) {   /* e.g. an early SIGUSR1 */
        clock_gettime(CLOCK_MONOTONIC, &ts);
        left = end - (ts.tv_sec * 1000L + ts.tv_nsec / 1000000L);
        if (left <= 0) break;
    }
    if (pr == 1 && read(pfd[0], &ok, 1) == 1 && ok == 1) rc = 0;
    close(pfd[0]);
    return rc;
}
