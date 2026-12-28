/* SPDX-License-Identifier: GPL-3.0-only */
/* Test of what pocket-inputd does while a port runs (scripts/test-port-levels.sh): power button, side switch, battery. The
 * real main.c with made-up pins, a pad that only notes what it is told, and a real process standing in for the port. */
#define main inputd_main
#include "main.c"
#undef main
#include "port_sys.h"
#include <sys/wait.h>

static int g_down[PIN_COUNT], g_side, g_n;
static struct { int code, val; } g_log[256];

int  sunxi_gpio_init(void) { return 0; }
void sunxi_gpio_close(void) {}
int  sunxi_gpio_set_cfg(uint32_t p, uint32_t m) { (void)p; (void)m; return 0; }
int  sunxi_gpio_read(uint32_t p) {
    for (int i = 0; i < PIN_COUNT; ++i) if (g_pins[i].gpio == p) return i == PIN_FN ? g_side : !g_down[i];
    return -1;
}
void uinput_pad_emit(uinput_pad_t *p, unsigned short t, unsigned short c, int v) {
    (void)p;
    static int state[KEY_CNT];
    if (t == EV_KEY) { if (state[c] == v) return; state[c] = v; }
    if (g_n < 256) { g_log[g_n].code = c; g_log[g_n++].val = v; }
}
int  uinput_pad_create(uinput_pad_t *p, const unsigned short *k, size_t n) { (void)p; (void)k; (void)n; return 0; }
void uinput_pad_destroy(uinput_pad_t *p) { (void)p; }
void uinput_pad_sync(uinput_pad_t *p) { (void)p; }

static char D[200];
static int g_bad;
static pid_t g_port;
static long g_t = 100000;   /* our clock */

static void ok(int good, const char *what) { printf("%s %s\n", good ? "ok  " : "FAIL", what); g_bad |= !good; }
static int said(int code, int val) { int n = 0; for (int i = 0; i < g_n; ++i) n += g_log[i].code == code && g_log[i].val == val; return n; }
static void put(const char *n, const char *t) { char p[256]; snprintf(p, sizeof(p), "%s/%s", D, n); FILE *f = fopen(p, "w"); fputs(t, f); fclose(f); }
static char state(void) {   /* T = stands still */
    char p[64], b[256] = "";
    usleep(30000);
    snprintf(p, sizeof(p), "/proc/%d/stat", (int)g_port);
    FILE *f = fopen(p, "r");
    if (!f) return '-';
    if (!fgets(b, sizeof(b), f)) b[0] = '\0';
    fclose(f);
    char *e = strrchr(b, ')');
    return e ? e[2] : '-';
}
static void round_(void) { port_state(g_t); quiet_check(); side_switch_tick(g_t); port_rest_tick(g_t); quiet_check(); }
static void after(long ms) { g_t += ms; round_(); }
static void see(int pin, int down) { g_down[pin] = down; scan_pin(pin, g_t); g_t += 2 * DB_RELEASE_MS; if (!down) scan_pin(pin, g_t); round_(); }
static void power(void) { port_rest_key(1, g_t); port_rest_key(0, g_t); round_(); }
static void slide(int raw) { g_side = raw; side_switch_level(raw, g_t); after(SIDE_DEBOUNCE_MS + 1); }

static void watch(void) { watchdog(); }   /* what main() asks each round */

static void port(int on, const char *side) {
    if (on) {
        char b[32];
        put("port-side", side);
        g_port = fork();
        if (!g_port) { setpgid(0, 0); signal(SIGTERM, SIG_DFL); for (;;) pause(); }
        setpgid(g_port, g_port);
        snprintf(b, sizeof(b), "%d\n", (int)g_port);
        put("port.pgid", b);
    } else {
        kill(-g_port, SIGKILL); waitpid(g_port, NULL, 0);
        ps_touch("port.pgid", 0);
    }
    run_watch_refresh();
    round_();
    g_n = 0;
}

int main(void) {
    snprintf(D, sizeof(D), "%s", getenv("POCKET_RUN_DIR"));
    for (int i = 0; i < PIN_COUNT; ++i) g_ps[i].fd = -1;
    port_watchdog_init();
    signal(SIGCHLD, SIG_DFL);
    hk_init(emit_pin, emit_key);
    side_switch_init(emit_side);
    apply_conf(1);
    run_watch_open();
    put("volume", "60\n"); put("light", "70\n");
    side_switch_level(0, g_t);
    put("capacity", "50\n"); put("status", "Discharging\n");

    port(1, "0 0 0\n");
    see(PIN_A, 1);
    ok(said(BTN_EAST, 1) == 1 && state() == 'S', "a port runs and gets its buttons");
    power();
    ok(state() == 'T' && port_rest_dark(), "power: it stands still, screen off");
    ok(said(BTN_EAST, 0) == 1, "what was held is let go");
    g_n = 0;
    see(PIN_A, 0); see(PIN_B, 1); see(PIN_RIGHT, 1); see(PIN_VOLUP, 1); see(PIN_VOLUP, 0); see(PIN_B, 0);
    see(PIN_MENU, 1); see(PIN_START, 1); watch(); see(PIN_START, 0); see(PIN_MENU, 0);
    int pressed = 0;
    for (int i = 0; i < g_n; ++i) pressed += g_log[i].val != 0;
    ok(pressed == 0 && state() == 'T', "in the dark no button does anything");
    usleep(1100000);
    power();
    ok(state() == 'S' && !port_rest_dark(), "power again: it goes on");
    char p[256];
    ok(ps_int(ps_run("port-rest", p, sizeof(p)), -1) >= 1, "the time in the dark is noted, not to be play time");
    g_n = 0;
    see(PIN_RIGHT, 0); see(PIN_A, 1);
    ok(said(BTN_EAST, 1) == 1 && said(ABS_HAT0X, 1) == 0, "buttons work again, one held from before stays silent");
    see(PIN_A, 0);

    /* MENU held for 2 s quits the port, but not when it is held for the brightness (2026-12-28). */
    see(PIN_MENU, 1); see(PIN_VOLDN, 1); watch(); usleep(1200000); watch(); see(PIN_VOLDN, 0); watch(); usleep(1200000); watch();
    ok(state() == 'S', "MENU held for the brightness: the port is not ended");
    see(PIN_MENU, 0); watch();

    slide(1);
    ok(ps_there("speaker-mute") && ps_there("mute-switch") && state() == 'S', "side switch: silent, the port goes on");
    slide(0);
    ok(!ps_there("speaker-mute") && !ps_there("mute-switch"), "and back: sound");
    power(); slide(1); power();
    ok(ps_there("speaker-mute"), "moved in the dark: counts too");
    slide(0);
    port(0, NULL);

    port(1, "6 0 0\n");
    see(PIN_MENU, 1); watch(); usleep(2100000); watch();
    ok(state() == 'S', "MENU alone for 2 s: the port goes on");
    see(PIN_START, 1); watch();
    ok(state() == 'Z', "MENU + START ends it");
    see(PIN_START, 0); see(PIN_MENU, 0); watch();
    port(0, NULL);
    put("conf/hotkeys.conf", "hold_quits=on\n"); apply_conf(0);
    port(1, "6 0 0\n");
    see(PIN_MENU, 1); watch(); usleep(2100000); watch();
    ok(state() == 'Z', "hold to quit, switched on: ends it");
    see(PIN_MENU, 0); watch();
    port(0, NULL);
    put("conf/hotkeys.conf", "quit_hold=on\n"); apply_conf(0);
    ok(!g_conf.quit_hold, "a file from before, with the old default: off");

    port(1, "1 0 0\n");
    slide(1);
    see(PIN_A, 1); see(PIN_A, 0);
    ok(state() == 'T' && said(BTN_EAST, 1) == 0 && !port_rest_dark(), "side switch on lock: it stands still, buttons locked");
    power(); power();
    ok(state() == 'T', "power on top of the lock does not start it");
    slide(0);
    ok(state() == 'S', "unlocked: it goes on");
    port(0, NULL);

    port(1, "0 1 0\n");   /* inverted: raw 0 is on */
    slide(1);
    ok(!ps_there("speaker-mute"), "inverted switch");
    slide(0);
    ok(ps_there("speaker-mute"), "inverted switch, the other way");
    ps_touch("speaker-mute", 0); ps_touch("mute-switch", 0);

    put("capacity", "3\n"); after(3001); after(30001);
    ok(state() == 'S', "3 %: the port goes on");
    put("capacity", "2\n"); after(30001); after(5001);
    put("status", "Charging\n"); after(5001); after(3001);
    ok(state() == 'S', "2 % but plugged in: it goes on");
    put("status", "Discharging\n"); after(30001); after(5001);
    power();
    ok(state() == 'T', "2 %, twice: not yet");
    after(5001); after(3001);
    int st = 0;
    usleep(50000);
    ok(waitpid(g_port, &st, WNOHANG) == g_port && WIFSIGNALED(st) && WTERMSIG(st) == SIGTERM, "2 %, three times: ended in time, even while it stood still");
    ps_touch("port.pgid", 0);
    run_watch_refresh(); round_();
    ok(!port_rest_quiet() && !port_rest_dark(), "no port: everything as before");
    return g_bad;
}
