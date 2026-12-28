/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd — derived in part from MustardOS frontend (GPL-3.0); see NOTICE. */
#include "uinput_pad.h"

#include <fcntl.h>
#include <linux/uinput.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static int setup_abs(int fd, unsigned short code, int min_v, int max_v) {
    struct uinput_abs_setup abs_setup;
    memset(&abs_setup, 0, sizeof(abs_setup));
    abs_setup.code = code;
    abs_setup.absinfo.minimum = min_v;
    abs_setup.absinfo.maximum = max_v;
    if (ioctl(fd, UI_SET_ABSBIT, code) < 0) return -1;
    return ioctl(fd, UI_ABS_SETUP, &abs_setup);
}

int uinput_pad_create(uinput_pad_t *pad, const unsigned short *keys, size_t key_count) {
    memset(pad, 0, sizeof(*pad));
    pad->fd = open("/dev/uinput", O_RDWR | O_NONBLOCK);
    if (pad->fd < 0) return -1;

    ioctl(pad->fd, UI_SET_EVBIT, EV_KEY);
    ioctl(pad->fd, UI_SET_EVBIT, EV_ABS);
    ioctl(pad->fd, UI_SET_EVBIT, EV_SW);
    ioctl(pad->fd, UI_SET_EVBIT, EV_FF);
    ioctl(pad->fd, UI_SET_FFBIT, FF_RUMBLE);
    ioctl(pad->fd, UI_SET_SWBIT, SW_TABLET_MODE);

    for (size_t i = 0; i < key_count; ++i) {
        ioctl(pad->fd, UI_SET_KEYBIT, keys[i]);
    }

    setup_abs(pad->fd, ABS_X, -32767, 32767);
    setup_abs(pad->fd, ABS_Y, -32767, 32767);
    setup_abs(pad->fd, ABS_RX, -32767, 32767);
    setup_abs(pad->fd, ABS_RY, -32767, 32767);
    setup_abs(pad->fd, ABS_HAT0X, -1, 1);
    setup_abs(pad->fd, ABS_HAT0Y, -1, 1);

    struct uinput_setup usetup;
    memset(&usetup, 0, sizeof(usetup));
    snprintf(usetup.name, sizeof(usetup.name), "PocketOS-Gamepad");
    usetup.id.bustype = BUS_VIRTUAL;
    usetup.id.vendor  = 0x504F; /* "PO" */
    usetup.id.product = 0x0003; /* the same on every device: the SDL mapping goes by it */
    usetup.id.version = 0x0001;
    usetup.ff_effects_max = UINPUT_PAD_EFFECTS;

    if (ioctl(pad->fd, UI_DEV_SETUP, &usetup) < 0 || ioctl(pad->fd, UI_DEV_CREATE) < 0) {
        close(pad->fd);
        pad->fd = -1;
        return -1;
    }
    return 0;
}

void uinput_pad_destroy(uinput_pad_t *pad) {
    if (pad->fd >= 0) {
        ioctl(pad->fd, UI_DEV_DESTROY);
        close(pad->fd);
        pad->fd = -1;
    }
}

void uinput_pad_emit(uinput_pad_t *pad, unsigned short type, unsigned short code, int val) {
    struct input_event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = type;
    ev.code = code;
    ev.value = val;
    ssize_t unused = write(pad->fd, &ev, sizeof(ev));
    (void)unused;
}

void uinput_pad_sync(uinput_pad_t *pad) {
    uinput_pad_emit(pad, EV_SYN, SYN_REPORT, 0);
}
