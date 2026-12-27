/* SPDX-License-Identifier: GPL-3.0-only */
/* Test of a button held while pocket-inputd reads its settings again (scripts/test-reload.sh): the real main.c, hotkey.c
 * and debounce.c with made-up pins and a pad that only notes what it is told. */
#define main inputd_main
#include "main.c"
#undef main

static int g_down[PIN_COUNT], g_n;
static struct { int code, val; } g_log[64];

int  sunxi_gpio_init(void) { return 0; }
void sunxi_gpio_close(void) {}
int  sunxi_gpio_set_cfg(uint32_t p, uint32_t m) { (void)p; (void)m; return 0; }
int  sunxi_gpio_read(uint32_t p) {
    for (int i = 0; i < PIN_COUNT; ++i) if (g_pins[i].gpio == p) return i == PIN_FN ? 0 : !g_down[i];
    return -1;
}
void uinput_pad_emit(uinput_pad_t *p, unsigned short t, unsigned short c, int v) {
    (void)p;
    static int state[KEY_CNT];
    if (t == EV_KEY) { if (state[c] == v) return; state[c] = v; }   /* like the kernel: no change, no event */
    if (g_n < 64) { g_log[g_n].code = c; g_log[g_n++].val = v; }
}

int  uinput_pad_create(uinput_pad_t *p, const unsigned short *k, size_t n) { (void)p; (void)k; (void)n; return 0; }
void uinput_pad_destroy(uinput_pad_t *p) { (void)p; }
void uinput_pad_sync(uinput_pad_t *p) { (void)p; }

static int g_bad;
static int said(int code, int val) { int n = 0; for (int i = 0; i < g_n; ++i) n += g_log[i].code == code && g_log[i].val == val; return n; }
static void ok(int good, const char *what) { printf("%s %s\n", good ? "ok  " : "FAIL", what); g_bad |= !good; }
static void see(int pin, int down) {
    long now = now_ms();
    g_down[pin] = down;
    scan_pin(pin, now);
    if (!down) scan_pin(pin, now + 2 * DB_RELEASE_MS);
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    for (int i = 0; i < PIN_COUNT; ++i) g_ps[i].fd = -1;
    hk_init(emit_pin, emit_key);
    apply_conf(1);

    see(PIN_A, 1); see(PIN_RIGHT, 1);
    ok(said(BTN_EAST, 1) == 1 && said(BTN_SOUTH, 1) == 0, "A is A");
    FILE *f = fopen(argv[1], "w");
    if (!f) return 2;
    fputs("a=b\nb=a\n", f); fclose(f);
    g_n = 0;
    apply_conf(0);
    ok(said(BTN_EAST, 0) == 1 && said(ABS_HAT0X, 0) == 1, "new settings: what was held is let go");
    ok(said(BTN_SOUTH, 1) == 0 && said(ABS_HAT0X, 1) == 0, "the held button is not sent again as something else");
    see(PIN_A, 0); see(PIN_RIGHT, 0);
    ok(said(BTN_SOUTH, 1) == 0, "nor when it is let go");
    g_n = 0;
    see(PIN_A, 1); see(PIN_RIGHT, 1);
    ok(said(BTN_SOUTH, 1) == 1 && said(ABS_HAT0X, 1) == 1, "the next press works, with the new meaning");
    see(PIN_A, 0);
    ok(said(BTN_SOUTH, 0) == 1, "and its release");
    return g_bad;
}
