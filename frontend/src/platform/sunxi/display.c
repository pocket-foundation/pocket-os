/* SPDX-License-Identifier: AGPL-3.0-only */
/* Backlight, panel power and framebuffer export through Allwinner's display driver, "disp2" (platform.h). */
#define _POSIX_C_SOURCE 200809L
#include "platform/platform.h"
#include "core/sys_hw_priv.h"

#include <dirent.h>
#include <fcntl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <unistd.h>
#ifdef __linux__
#include <linux/fb.h>
#endif

/* ---- Backlight --------------------------------------------------------------
 * Fallback chain, probed once:
 *   1. /sys/class/disp/disp/attr/lcdbl           (raw 0..255)
 *   2. /dev/disp ioctl DISP_LCD_SET_BRIGHTNESS    (0x102, args {0, raw, 0, 0}; raw 1..255, 0 = off)
 *   3. /sys/class/backlight/<dev>/brightness      (scaled to max_brightness)
 * The DT sets lcd_pwm_max_limit = 200: the disp driver applies that cap to the PWM
 * duty itself. Stock TrimUI firmware still sends the full 1..255 range through the
 * same ioctl, so PocketOS does too . Lower it to 200 if the top of the
 * slider turns out to be flat on the device. */
#define DISP_LCD_SET_BRIGHTNESS 0x102
#define DISP_LCD_GET_BRIGHTNESS 0x103
#define LCDBL_PATH "/sys/class/disp/disp/attr/lcdbl"

enum { BL_UNPROBED = 0, BL_NONE, BL_LCDBL, BL_DISP, BL_CLASS };
static int  g_bl_path = BL_UNPROBED;
static char g_bl_class[256];
static int  g_bl_class_max = 255;

static long disp_ioctl(unsigned long cmd, unsigned long val) {
    int fd = open("/dev/disp", O_RDWR | O_CLOEXEC);
    if (fd < 0) return -1;
    unsigned long args[4] = {0, val, 0, 0};
    long rc = ioctl(fd, cmd, args);
    close(fd);
    return rc;
}

static void bl_probe(void) {
    if (g_bl_path != BL_UNPROBED) return;
    g_bl_path = BL_NONE;
    if (access(LCDBL_PATH, W_OK) == 0) {
        g_bl_path = BL_LCDBL;
    } else if (access("/dev/disp", R_OK | W_OK) == 0 && disp_ioctl(DISP_LCD_GET_BRIGHTNESS, 0) >= 0) {
        g_bl_path = BL_DISP;
    } else {
        DIR *d = opendir("/sys/class/backlight");
        struct dirent *de;
        while (d && (de = readdir(d)) != NULL) {
            if (de->d_name[0] == '.') continue;
            char maxp[300];
            snprintf(g_bl_class, sizeof(g_bl_class), "/sys/class/backlight/%.180s/brightness", de->d_name);
            snprintf(maxp, sizeof(maxp), "/sys/class/backlight/%.180s/max_brightness", de->d_name);
            int mx = sys_hw_read_int(maxp);
            g_bl_class_max = mx > 0 ? mx : 255;
            g_bl_path = BL_CLASS;
            break;
        }
        if (d) closedir(d);
    }
    static const char *names[] = {"?", "none", "lcdbl sysfs", "/dev/disp ioctl", "backlight class"};
    fprintf(stderr, "[PocketOS] backlight path: %s (current raw %d)\n", names[g_bl_path],
            g_bl_path == BL_LCDBL ? sys_hw_read_int(LCDBL_PATH)
            : g_bl_path == BL_DISP ? (int)disp_ioctl(DISP_LCD_GET_BRIGHTNESS, 0)
            : g_bl_path == BL_CLASS ? sys_hw_read_int(g_bl_class) : -1);
}

int plat_lcd_level_now(void) {
    if (g_bl_path == BL_LCDBL) return sys_hw_read_int(LCDBL_PATH);
    if (g_bl_path == BL_DISP) return (int)disp_ioctl(DISP_LCD_GET_BRIGHTNESS, 0);
    return g_bl_path == BL_CLASS ? sys_hw_read_int(g_bl_class) : -1;
}

void plat_lcd_level(int raw) {
    if (raw < 0) raw = 0;
    if (raw > 255) raw = 255;
    bl_probe();
    char buf[16];
    switch (g_bl_path) {
        case BL_LCDBL:
            snprintf(buf, sizeof(buf), "%d\n", raw);
            sys_hw_write_file(LCDBL_PATH, buf);
            break;
        case BL_DISP:
            disp_ioctl(DISP_LCD_SET_BRIGHTNESS, (unsigned long)raw);
            break;
        case BL_CLASS:
            snprintf(buf, sizeof(buf), "%d\n", (raw * g_bl_class_max + 127) / 255);
            sys_hw_write_file(g_bl_class, buf);
            break;
        default: break;
    }
}

/* The gamma table of the panel's timing controller: after all layers, so games, films and ports get it too.
 * args {0, table, bytes}, 256 x 0x00RRGGBB; it holds from the next vblank and stays until the next one. */
#define DISP_LCD_SET_GAMMA_TABLE 0x10b
#define DISP_LCD_GAMMA_ENABLE    0x10c

int plat_lcd_curve(int top, int gamma) {
    int fd = open("/dev/disp", O_RDWR | O_CLOEXEC);
    if (fd < 0) return -1;
    uint32_t t[256];
    for (int i = 0; i < 256; ++i) {
        uint32_t c = (uint32_t)(255.0 * top / 100 * pow(i / 255.0, gamma / 100.0) + 0.5);
        t[i] = c << 16 | c << 8 | c;
    }
    unsigned long args[4] = {0, (unsigned long)t, sizeof(t), 0}, on[4] = {0};
    int rc = ioctl(fd, DISP_LCD_SET_GAMMA_TABLE, args) == 0 && ioctl(fd, DISP_LCD_GAMMA_ENABLE, on) == 0 ? 0 : -1;
    close(fd);
    return rc;
}

/* 4 = FB_BLANK_POWERDOWN */
void plat_fb_blank(int blank) { sys_hw_write_file("/sys/class/graphics/fb0/blank", blank ? "4\n" : "0\n"); }

/* LCD output on / off (docs/brick-pro-hardware.md "Screen off"). fb0/blank only
 * disables the layer; DISP_DEVICE_SWITCH {0, type, 0} runs the panel's close /
 * open flow and stops the 60 Hz vsync irq. Both directions block ~1 s; the
 * same type again is a no-op. DISP_GET_OUTPUT_TYPE: 1 (LCD) while on, 0 off. */
#define DISP_GET_OUTPUT_TYPE 0x09
#define DISP_DEVICE_SWITCH   0x0F
#define DISP_OUT_NONE 0
#define DISP_OUT_LCD  1

int plat_lcd_output_is_on(void) {
    long type = disp_ioctl(DISP_GET_OUTPUT_TYPE, 0);
    return type == DISP_OUT_LCD ? 1 : type == DISP_OUT_NONE ? 0 : -1;   /* else: another output, or the query failed */
}
void plat_lcd_output_off(void) {
    long rc = disp_ioctl(DISP_DEVICE_SWITCH, DISP_OUT_NONE);
    if (rc) fprintf(stderr, "[PocketOS] display engine off: %ld\n", rc);
}
void plat_lcd_output_on(void) {
    if (plat_lcd_output_is_on() != 0) return;
    long rc = disp_ioctl(DISP_DEVICE_SWITCH, DISP_OUT_LCD);
    if (rc) fprintf(stderr, "[PocketOS] display engine on: %ld\n", rc);
}

int plat_fb_dmabuf(void) {
#ifdef __linux__
    struct { uint32_t fd, flags; } e = {0, 0};
    int fd = open(PLAT_FB, O_RDWR | O_CLOEXEC);
    if (fd < 0) return -1;
    int r = ioctl(fd, _IOR('F', 0x21, e), &e);   /* FBIOGET_DMABUF of the vendor kernel */
    close(fd);
    if (r != 0 || e.fd <= 2) return -1;
    fcntl((int)e.fd, F_SETFD, FD_CLOEXEC);
    return (int)e.fd;
#else
    return -1;
#endif
}

int plat_fb_page(unsigned int **px, long *n) {
    *px = NULL; *n = 0;
#ifdef __linux__
    int fd = open(PLAT_FB, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    struct fb_var_screeninfo vi;
    struct fb_fix_screeninfo fi;
    int bpp = 0;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &vi) == 0 && ioctl(fd, FBIOGET_FSCREENINFO, &fi) == 0) {
        bpp = (int)vi.bits_per_pixel;
        size_t len = (size_t)fi.line_length * vi.yres;
        if (bpp == 32 && len && len <= 64u << 20 && (*px = malloc(len))) {
            if (pread(fd, *px, len, (off_t)fi.line_length * vi.yoffset) == (ssize_t)len) *n = (long)(len / 4);
            else { free(*px); *px = NULL; }
        }
    }
    close(fd);
    return bpp;
#else
    return 0;
#endif
}
