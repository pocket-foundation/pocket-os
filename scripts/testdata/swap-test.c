/* SPDX-License-Identifier: AGPL-3.0-only */
/* Test of the A / B swap (scripts/test-swap.sh): what main_input.c, ui_ab() and the move from 1.0.0 do. */
#include "core/prefs.h"
#include "core/sys_hw.h"
#include "core/ui.h"
#include "domains/settings/ctrl_conf.h"
#include "main_input.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* What prefs.c, ctrl_conf.c and main_input.c want from the rest of the UI. */
void sfx_boot_mirror(int a, int b) { (void)a; (void)b; }
void companion_tell(void) {}
void later_flush(void) {}
void later_run(void (*fn)(void), unsigned ms) { (void)ms; fn(); }
int  dev_snapshot_active(void) { return 0; }
void stick_set_left(int a, int v) { (void)a; (void)v; }
int  stick_busy(void) { return 0; }
int  sys_hw_is_handheld(void) { return 0; }

static int g_bad;
static void ok(int good, const char *what) { printf("%s %s\n", good ? "ok  " : "FAIL", what); g_bad |= !good; }

static void put(const char *dir, const char *file, const char *text) {
    char p[600];
    snprintf(p, sizeof(p), "%s/%s", dir, file);
    if (!text) { remove(p); return; }
    FILE *f = fopen(p, "w");
    if (!f) exit(2);
    fputs(text, f);
    fclose(f);
}

static void start(const char *dir, const char *settings, const char *buttons) {
    put(dir, "settings.conf", settings);
    put(dir, "settings.conf.bak", NULL);
    put(dir, "buttons.conf", buttons);
    sys_prefs_t p;
    sys_hw_prefs_load(&p);
    ctrl_swap_move();
    sys_hw_prefs_load(&p);   /* what a later start reads */
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    const char *d = argv[1];
    ctrl_remap_t m;

    start(d, "brightness=50\n", NULL);
    ok(!ui_swap_ab() && main_input_joy_btn(0) == ACT_BACK && main_input_joy_btn(1) == ACT_CONFIRM, "as shipped: A confirms, B goes back");
    ok(!strcmp(ui_ab("Press A again"), "Press A again"), "as shipped: sentences stay");

    start(d, "brightness=50\n", "a=b\nb=a\n");
    ctrl_remap_load(&m);
    ok(ctrl_remap_is_default(&m), "the swap of 1.0.0 is taken out of the pad, so out of the games");
    ok(ui_swap_ab() && prefs_get()->brightness == 50, "and becomes the setting for our screens, other settings stay");
    ok(main_input_joy_btn(0) == ACT_CONFIRM && main_input_joy_btn(1) == ACT_BACK, "swapped: B confirms, A goes back");
    ok(main_input_joy_btn(2) == ACT_CTX && main_input_joy_btn(22) == ACT_GK_PAUSE && main_input_joy_btn(23) == ACT_GK_RESET,
       "swapped: X and the shortcuts in a game stay");
    ok(!strcmp(ui_ab("A keeps it, B puts yours back. BIOS, GBA"), "B keeps it, A puts yours back. BIOS, GBA"), "swapped: the letters in sentences follow");

    start(d, "brightness=50\n", "a=b\nb=a\nx=y\ny=x\n");
    ctrl_remap_load(&m);
    ok(ui_swap_ab() && m.fn[CP_A] == CP_A && m.fn[CP_B] == CP_B && m.fn[CP_X] == CP_Y && m.fn[CP_Y] == CP_X, "other mappings of the user stay");

    start(d, "swap_ab=0\nswap_moved=1\n", "a=b\nb=a\n");
    ctrl_remap_load(&m);
    ok(!ui_swap_ab() && m.fn[CP_A] == CP_B, "a mapping made later in Button mapping is left alone");
    return g_bad;
}
