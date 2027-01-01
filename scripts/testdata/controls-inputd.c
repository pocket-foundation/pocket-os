/* SPDX-License-Identifier: GPL-3.0-only */
/* "Check the controls", the side of pocket-inputd (scripts/test-controls.sh): the real main.c with made-up pins, a pad that
 * only notes what it is told, and this program as the page at the other end of the pipe. */
#define main inputd_main
#include "main.c"
#undef main
#include <fcntl.h>
#include <sys/stat.h>

static int g_down[PIN_COUNT], g_fn, g_n, g_bad, g_rd = -1;
static struct { int code, val; } g_log[64];
static char g_dir[200], g_got[4096];

int  sunxi_gpio_init(void) { return 0; }
void sunxi_gpio_close(void) {}
int  sunxi_gpio_set_cfg(uint32_t p, uint32_t m) { (void)p; (void)m; return 0; }
int  sunxi_gpio_read(uint32_t p) {
    for (int i = 0; i < PIN_COUNT; ++i) if (g_pins[i].gpio == p) return i == PIN_FN ? g_fn : !g_down[i];
    return -1;
}
void uinput_pad_emit(uinput_pad_t *p, unsigned short t, unsigned short c, int v) {
    (void)p;
    static int state[KEY_CNT];
    if (t == EV_KEY) { if (state[c] == v) return; state[c] = v; }
    if (g_n < 64) { g_log[g_n].code = c; g_log[g_n++].val = v; }
}
int  uinput_pad_create(uinput_pad_t *p, const unsigned short *k, size_t n) { (void)p; (void)k; (void)n; return 0; }
void uinput_pad_destroy(uinput_pad_t *p) { (void)p; }
void uinput_pad_sync(uinput_pad_t *p) { (void)p; }

static void ok(int good, const char *what) { printf("%s %s\n", good ? "ok  " : "FAIL", what); if (!good) printf("      heard: %s\n", g_got); g_bad |= !good; }
static int  said(int code, int val) { int n = 0; for (int i = 0; i < g_n; ++i) n += g_log[i].code == code && g_log[i].val == val; return n; }
static const char *hear(void) {
    ssize_t n = g_rd >= 0 ? read(g_rd, g_got, sizeof(g_got) - 1) : 0;
    g_got[n > 0 ? n : 0] = '\0';
    for (char *p = g_got; *p; ++p) if (*p == '\n') *p = '|';
    return g_got;
}
static long g_now;
static void round_(void) { run_watch_refresh(); pad_test_check(run_watch_flag(RW_PADTEST), g_now); quiet_check(); }
static void pin(int i, int down, long at) { g_down[i] = down; g_now = at; scan_pin(i, at); }
static void tap(int i, long at) { pin(i, 1, at); pin(i, 0, at + 60); scan_pin(i, at + 90); }
static void page(void) {
    char a[256], b[256];
    snprintf(a, sizeof(a), "%s/.pad", g_dir); snprintf(b, sizeof(b), "%s/pad-test", g_dir);
    unlink(b); mkfifo(a, 0600);
    g_rd = open(a, O_RDONLY | O_NONBLOCK);
    rename(a, b);
}
static int motor_is(char c) {
    char p[256], v = '0';
    snprintf(p, sizeof(p), "%s/motor", g_dir);
    int f = open(p, O_RDONLY);
    if (f >= 0) { if (read(f, &v, 1) != 1) v = '0'; close(f); }
    return v == c;
}

int main(int argc, char **argv) {
    char p[256];
    struct stat st;
    if (argc != 2) return 2;
    snprintf(g_dir, sizeof(g_dir), "%s", argv[1]);
    snprintf(p, sizeof(p), "%s/motor", g_dir);
    close(open(p, O_CREAT | O_WRONLY, 0600));
    setenv("POCKET_RUMBLE", p, 1);
    signal(SIGPIPE, on_signal);
    for (int i = 0; i < PIN_COUNT; ++i) g_ps[i].fd = -1;
    g_now = 100000;
    hk_init(emit_pin, emit_key);
    side_switch_init(emit_side);
    apply_conf(1);
    run_watch_open();
    scan_pin(PIN_FN, g_now);

    snprintf(p, sizeof(p), "%s/pad-test", g_dir);
    mkfifo(p, 0600);
    round_();
    ok(!pad_test_on() && stat(p, &st) != 0, "a pipe nobody reads (a UI that died) is cleared away");

    pin(PIN_A, 1, 101000);
    g_n = 0;
    page(); round_();
    ok(pad_test_on() && said(BTN_EAST, 0) == 1, "the page opens: A, still held, is let go for everybody else");
    ok(!strcmp(hear(), "h a|w 0|"), "the page hears what is held and where the switch is");
    g_n = 0;
    pin(PIN_A, 0, 101200); scan_pin(PIN_A, 101230);
    ok(!strcmp(hear(), "u a|"), "its release");

    tap(PIN_VOLUP, 102000); tap(PIN_HOME, 102200); tap(PIN_UP, 102400);
    pin(PIN_MENU, 1, 102600); tap(PIN_VOLDN, 102700); pin(PIN_MENU, 0, 103000); scan_pin(PIN_MENU, 103030);
    hk_tick(103600);
    ok(!strcmp(hear(), "d vol+|u vol+|d home|u home|d up|u up|d menu|d vol-|u vol-|u menu|"), "every button by its own name, no shortcut");
    ok(g_n == 0, "and nothing on the pad");

    pin(PIN_L3, 1, 104000);
    ok(motor_is('1') && rumble_tick(104500) == -1 && motor_is('1'), "a stick pressed in buzzes as long as it is held");
    pin(PIN_L3, 0, 105000); scan_pin(PIN_L3, 105030);
    ok(motor_is('0'), "and stops");
    hear();

    pin(PIN_Y, 1, 106000); pin(PIN_Y, 0, 106006); pin(PIN_Y, 1, 106018); pin(PIN_Y, 0, 106150); scan_pin(PIN_Y, 106180);
    ok(!strcmp(hear(), "d y|u y|"), "a contact open for 12 ms: one press, as for a game");
    pin(PIN_Y, 1, 107000); pin(PIN_Y, 0, 107003); pin(PIN_Y, 1, 107005); pin(PIN_Y, 0, 107150); pin(PIN_Y, 1, 107152); pin(PIN_Y, 0, 107154); scan_pin(PIN_Y, 107180);
    ok(!strcmp(hear(), "d y|u y|"), "the bounce of a good contact, down and up: nothing");
    pin(PIN_Y, 1, 108000); pin(PIN_Y, 0, 108100); pin(PIN_Y, 1, 108102); pin(PIN_Y, 0, 108300); scan_pin(PIN_Y, 108330);
    ok(!strcmp(hear(), "d y|u y|"), "a short gap in the middle of a hold: one press");
    pin(PIN_Y, 1, 109000); pin(PIN_Y, 0, 109060); scan_pin(PIN_Y, 109085); pin(PIN_Y, 1, 109120); pin(PIN_Y, 0, 109180); scan_pin(PIN_Y, 109210);
    ok(!strcmp(hear(), "d y|u y|d y|u y|"), "two real presses are two presses");

    g_fn = 1; scan_pin(PIN_FN, 110000); side_switch_tick(110050);
    ok(!strcmp(hear(), "w 1|"), "the side switch");
    pad_test_sticks(2048, 2048, 2048, 2048, 110100); pad_test_sticks(2050, 2046, 2048, 2048, 110110); pad_test_sticks(2950, 2048, 2048, 2048, 110120);
    ok(!strcmp(hear(), "s 2048 2048 2048 2048|s 2950 2048 2048 2048|"), "the sticks, without their noise");

    pin(PIN_L3, 1, 111000); pin(PIN_B, 1, 111100);
    hear(); close(g_rd); g_rd = -1; g_n = 0;
    pin(PIN_X, 1, 111200); round_(); round_();
    ok(!pad_test_on() && motor_is('0'), "the page dies: the pipe closes, the motor stops");
    unlink(p); round_();
    pin(PIN_X, 0, 111300); scan_pin(PIN_X, 111330); pin(PIN_B, 0, 111300); scan_pin(PIN_B, 111330); pin(PIN_L3, 0, 111300); scan_pin(PIN_L3, 111330);
    ok(said(BTN_NORTH, 1) == 0 && said(BTN_SOUTH, 1) == 0, "what was held then does nothing");
    g_n = 0; tap(PIN_B, 112000); tap(PIN_UP, 112200);
    ok(said(BTN_SOUTH, 1) == 1 && said(ABS_HAT0Y, -1) == 1, "the next press works as always");
    return g_bad;
}
