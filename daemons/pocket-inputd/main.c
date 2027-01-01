/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd — derived in part from MustardOS frontend (GPL-3.0); see NOTICE.
 *
 * Power (docs/brick-pro-hardware.md "Controls configuration"): the loop blocks in poll()
 * and wakes only for work.
 *   - Buttons, D-pad and the FN switch: GPIO edge interrupts (gpio_irq.c), so
 *     an untouched pad costs nothing. A pin that refuses an interrupt is read
 *     from the PIO registers at 250 Hz for 2 s after any input, else 60 Hz.
 *   - Sticks (I2C, no interrupt line): 250 Hz while one is off centre or moved
 *     in the last 2 s, 30 Hz when centred (100 Hz while a game or port runs),
 *     and not at all while the UI has the screen off (<run>/screen-off).
 *   - Headphone jack, run-dir flags (inotify) and timers for the hotkey,
 *     watchdog and jack debounce only add a timeout when one is pending. */
#define _GNU_SOURCE
#include <errno.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "gpio_irq.h"
#include "debounce.h"
#include "hotkey.h"
#include "i2c_stick.h"
#include "input_conf.h"
#include "jack.h"
#include "pad_test.h"
#include "port_watchdog.h"
#include "port_levels.h"
#include "port_rest.h"
#include "port_side.h"
#include "rumble.h"
#include "run_watch.h"
#include "side_switch.h"
#include "sunxi_gpio.h"
#include "uinput_pad.h"

#define FAST_MS        4     /* 250 Hz */
#define STICK_IDLE_MS  66    /* ~15 Hz, sticks centred in menus (the first deflection switches to FAST_MS) */
#define STICK_GAME_MS  10    /* 100 Hz, centred while a game / port runs */
#define BTN_IDLE_MS    16    /* polled-pin fallback only */
#define ACTIVE_MS      2000
#define NOWATCH_MS     500   /* run-dir check when inotify is missing */

typedef struct {
    int fd;     /* edge-event fd, or -1 = polled */
    int prev;   /* pressed (FN: raw level) */
    int pass;   /* reached the pad at press time (not eaten by a hotkey) */
    debounce_t db;   /* a release waiting to be believed */
} pin_state_t;

static pin_state_t  g_ps[PIN_COUNT];
static input_conf_t g_conf;
static uinput_pad_t g_pad;
static int          g_dirty;
static int          g_hat_x, g_hat_y;
static int          g_lx, g_ly, g_rx, g_ry;
static long         g_btn_at = -ACTIVE_MS, g_stick_at = -ACTIVE_MS;
/* VOL+ / VOL- / KEY_MEDIA have two sources: the pad buttons (or a hotkey) and
 * the headset buttons on the jack device. The pad reports the OR of both. */
static const unsigned short k_merged[3] = {KEY_VOLUMEUP, KEY_VOLUMEDOWN, KEY_MEDIA};
static int g_src_pad[3], g_emitted[3];

static int g_quiet;   /* a port stands still (port_rest.c): presses go nowhere, releases still do */

static int g_debug;   /* POCKET_INPUTD_DEBUG=1: log every pin change */
static volatile sig_atomic_t g_running = 1, g_reload = 0, g_resync = 0;

static void on_signal(int sig) {
    if (sig == SIGHUP) g_reload = 1;
    else if (sig == SIGCONT) g_resync = 1;
    else if (sig == SIGPIPE) return;   /* the control check went away (pad_test.c); not SIG_IGN: programs we start would keep that */
    else g_running = 0;
}

static long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

static int merged_index(unsigned short code) {
    for (int i = 0; i < 3; ++i) if (k_merged[i] == code) return i;
    return -1;
}

static void sync_merged(void) {
    for (int i = 0; i < 3; ++i) {
        int want = !g_quiet && (g_src_pad[i] || jack_key(i == 0 ? JACK_KEY_VOLUP : i == 1 ? JACK_KEY_VOLDN : JACK_KEY_MEDIA));
        if (want == g_emitted[i]) continue;
        g_emitted[i] = want;
        uinput_pad_emit(&g_pad, EV_KEY, k_merged[i], want);
        g_dirty = 1;
    }
}

static void emit_key(unsigned short code, int value) {
    if (g_quiet && value) return;
    /* A port owns the screen (the UI is not running): brightness keys are
     * answered here, like VOL+/- (port_levels.c). */
    if (value == 1 && port_watchdog_active() && (code == KEY_BRIGHTNESSUP || code == KEY_BRIGHTNESSDOWN))
        port_levels_light(code == KEY_BRIGHTNESSUP ? +1 : -1, now_ms());
    int m = merged_index(code);
    if (m >= 0) { g_src_pad[m] = value; sync_merged(); return; }
    uinput_pad_emit(&g_pad, EV_KEY, code, value);
    g_dirty = 1;
}

static void emit_pin(int pin, int value) {
    unsigned short code = pin < PIN_REMAPPABLE ? g_conf.remap[pin] : g_pins[pin].code;
    if (code) emit_key(code, value);
}

static void update_hat(void) {
#define HELD(p) (!g_quiet && g_ps[p].prev && g_ps[p].pass)
    int hx = HELD(PIN_RIGHT) - HELD(PIN_LEFT), hy = HELD(PIN_DOWN) - HELD(PIN_UP);
#undef HELD
    if (hx != g_hat_x) { g_hat_x = hx; uinput_pad_emit(&g_pad, EV_ABS, ABS_HAT0X, hx); g_dirty = 1; }
    if (hy != g_hat_y) { g_hat_y = hy; uinput_pad_emit(&g_pad, EV_ABS, ABS_HAT0Y, hy); g_dirty = 1; }
}

static void set_pin(int i, int pressed, long now) {
    if (pressed == g_ps[i].prev) return;
    g_ps[i].prev = pressed;
    if (g_debug) fprintf(stderr, "pocket-inputd: %s %s\n", g_pins[i].name, pressed ? "down" : "up");
    if (i == PIN_FN) { side_switch_level(pressed, now); return; }   /* debounced, side_switch.c */
    g_btn_at = now;
    if (pad_test_on()) { g_ps[i].pass = 0; pad_test_button(g_pins[i].name, pressed); return; }
    int pass = hk_button(i, pressed, now);
    if (pressed) g_ps[i].pass = pass && !g_quiet;
    if (i >= PIN_UP) update_hat();
    else if (pass) emit_pin(i, pressed);
}

/* Level -> state: buttons and the D-pad are active-low; FN reports its raw level. */
static void emit_side(int raw) {
    uinput_pad_emit(&g_pad, EV_SW, SW_TABLET_MODE, raw); g_dirty = 1;
    pad_test_side(raw);
    port_side_flip(raw, port_rest_dark(), now_ms());   /* only while a port runs */
}

static int read_pin(int i) {
    int v = g_ps[i].fd >= 0 ? gpio_irq_value(g_ps[i].fd) : -1;
    if (v < 0) v = sunxi_gpio_read(g_pins[i].gpio);
    if (v < 0) return -1;
    return i == PIN_FN ? v : (v == 0);
}

static void scan_pin(int i, long now) {
    int s = read_pin(i);
    if (s < 0) return;
    if (i != PIN_FN) s = db_level(&g_ps[i].db, g_ps[i].prev, s, 0, now);
    set_pin(i, s, now);
}

/* An edge fd fired: drain it and read the level. A tap that came and went within
 * one pass (level back to open) still presses; its release follows (debounce.h). */
static void irq_pin(int i, long now) {
    int fell = 0, rose = 0;
    gpio_irq_drain(g_ps[i].fd, &fell, &rose);
    int s = read_pin(i);
    if (s < 0) return;
    if (i != PIN_FN) s = db_level(&g_ps[i].db, g_ps[i].prev, s, fell, now);   /* active-low: falling = closed */
    set_pin(i, s, now);
}

/* Releases that waited long enough; returns ms until the next one, -1 = none. */
static long debounce_tick(long now) {
    long best = -1;
    for (int i = 0; i < PIN_FN; ++i) {
        long left = db_wait(&g_ps[i].db, now);
        if (left == 0) { scan_pin(i, now); left = db_wait(&g_ps[i].db, now); }
        if (left >= 0 && (best < 0 || left < best)) best = left;
    }
    return best;
}

static void let_go(void) {   /* of everything; what is still held stays silent until it is pressed again */
    for (int i = 0; i < PIN_COUNT; ++i)
        if (g_ps[i].prev && g_ps[i].pass && i < PIN_UP) emit_pin(i, 0);
    for (int i = 0; i < PIN_FN; ++i) g_ps[i].pass = 0;
    update_hat();
}

static void apply_conf(int first) {
    if (!first) let_go();   /* of the old mapping: sent now it would be a second press, of another button (2026-12-27) */
    input_conf_load(&g_conf);
    hk_configure(&g_conf);
    const hk_bind_t *q = &g_conf.bind[HK_QUIT];
    port_watchdog_configure(q->kind == HKB_CHORD, g_conf.quit_hold,
                            q->kind == HKB_CHORD && q->pin == PIN_START && g_conf.modifier == PIN_MENU);   /* the words are a picture of the UI's */
    if (!first) {
        long now = now_ms();
        for (int i = 0; i < PIN_FN; ++i) scan_pin(i, now);
        fprintf(stderr, "pocket-inputd: configuration reloaded\n");
    }
}

static void zero_sticks(void) {
    if (g_lx) uinput_pad_emit(&g_pad, EV_ABS, ABS_X, g_lx = 0);
    if (g_ly) uinput_pad_emit(&g_pad, EV_ABS, ABS_Y, g_ly = 0);
    if (g_rx) uinput_pad_emit(&g_pad, EV_ABS, ABS_RX, g_rx = 0);
    if (g_ry) uinput_pad_emit(&g_pad, EV_ABS, ABS_RY, g_ry = 0);
    g_dirty = 1;
}

static void poll_stick(int fd, unsigned addr, const stick_cal_t *cal, unsigned short ax, unsigned short ay,
                       int *lx, int *ly, long now) {
    int raw_x, raw_y, sx, sy;
    if (i2c_stick_read_raw(fd, (uint8_t)addr, &raw_x, &raw_y) != 0) return;
    i2c_stick_scale(raw_x, raw_y, cal, &sx, &sy);
    if (sx != *lx) { *lx = sx; uinput_pad_emit(&g_pad, EV_ABS, ax, sx); g_dirty = 1; g_stick_at = now; }
    if (sy != *ly) { *ly = sy; uinput_pad_emit(&g_pad, EV_ABS, ay, sy); g_dirty = 1; g_stick_at = now; }
}

static int quiet_now(void) { return port_rest_quiet() || pad_test_on(); }

static void quiet_check(void) {
    int q = quiet_now();
    if (q == g_quiet) return;
    if (q) { let_go(); zero_sticks(); hk_configure(&g_conf); }   /* no hotkey half pressed either */
    g_quiet = q;
    if (pad_test_on()) {
        for (int i = 0; i < PIN_FN; ++i) if (g_ps[i].prev) pad_test_held(g_pins[i].name);
        pad_test_side(side_switch_raw() > 0);
    }
    sync_merged();
    if (g_dirty) { uinput_pad_sync(&g_pad); g_dirty = 0; }   /* the port must find it there when it goes on */
}

static void port_state(long now) {
    int on = run_watch_flag(RW_PORT);
    port_watchdog_set_active(on); hk_set_port(on);
    if (!on) port_rest_active(0, now);   /* the screen on again, while the others still know the levels */
    port_levels_active(on); port_side_active(on);
    if (on) port_rest_active(1, now);
}

static long watchdog(void) {
    const hk_bind_t *q = &g_conf.bind[HK_QUIT];
    int other = 0;
    for (int i = 0; i < PIN_FN; ++i) other |= i != g_conf.modifier && g_ps[i].prev;
    return port_watchdog_tick(!g_quiet && g_ps[g_conf.modifier].prev, other, q->kind == HKB_OFF || g_quiet ? -1 : g_ps[q->pin].prev);
}

static void read_pad(long now) {   /* rumble, asked for through the pad */
    struct input_event e;
    while (read(g_pad.fd, &e, sizeof(e)) == (ssize_t)sizeof(e)) rumble_event(g_pad.fd, e.type, e.code, e.value, now);
}

static void test_sticks(int fd, long now) {
    int v[4];
    if (i2c_stick_read_raw(fd, DEV_STICK_ADDR_L, &v[0], &v[1]) == 0 && i2c_stick_read_raw(fd, DEV_STICK_ADDR_R, &v[2], &v[3]) == 0)
        pad_test_sticks(v[0], v[1], v[2], v[3], now);
}

static long min_wait(long a, long b) {
    if (a < 0) return b;
    if (b < 0) return a;
    return a < b ? a : b;
}

static int setup_signals(void) {
    /* AGENTS rule: sigaction without SA_RESTART so poll() returns on a signal.
     * The UI SIGSTOPs/SIGCONTs this daemon around suspend and sends SIGHUP after
     * saving sticks.conf / buttons.conf / hotkeys.conf. */
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    return sigaction(SIGINT, &sa, NULL) | sigaction(SIGTERM, &sa, NULL) |
           sigaction(SIGHUP, &sa, NULL) | sigaction(SIGPIPE, &sa, NULL) | sigaction(SIGCONT, &sa, NULL);
}

int main(int argc, char **argv) {
    /* S15pocket-audio: "pocket-inputd --jack" prints 1 (headphones in) or 0. */
    if (argc > 1 && strcmp(argv[1], "--jack") == 0) return jack_print_state();

    setup_signals();
    port_watchdog_init();
    g_debug = getenv("POCKET_INPUTD_DEBUG") != NULL;

    if (sunxi_gpio_init() < 0) {
        fprintf(stderr, "pocket-inputd: failed to map Sunxi GPIO (/dev/mem)\n");
        return 1;
    }

    /* Every key the pad can ever report: the physical codes plus the hotkey /
     * headset keys. Appended codes sort after KEY_HOMEPAGE, so SDL's raw button
     * indices 0..17 (frontend/src/main.c map_joy_btn) do not move. */
    unsigned short keys[PIN_COUNT + 4 + (HK_GAME_KEY_LAST - HK_GAME_KEY_FIRST + 1) + (HK_MUSIC_KEY_LAST - HK_MUSIC_KEY_FIRST + 1)];
    size_t nkeys = 0;
    for (int i = 0; i < PIN_COUNT; ++i) {
        sunxi_gpio_set_cfg(g_pins[i].gpio, SUNXI_GPIO_INPUT);
        if (g_pins[i].code) keys[nkeys++] = g_pins[i].code;
    }
    keys[nkeys++] = KEY_BRIGHTNESSDOWN;
    keys[nkeys++] = KEY_BRIGHTNESSUP;
    keys[nkeys++] = KEY_MEDIA;
    keys[nkeys++] = HK_KEY_SCREENSHOT;   /* hotkey: screenshot (hotkey.h) */
    for (unsigned short k = HK_GAME_KEY_FIRST; k <= HK_GAME_KEY_LAST; ++k) keys[nkeys++] = k;   /* in-game shortcuts */
    for (unsigned short k = HK_MUSIC_KEY_FIRST; k <= HK_MUSIC_KEY_LAST; ++k) keys[nkeys++] = k;   /* music in a game */

    int i2c_fd = i2c_stick_open(DEV_STICK_I2C);
    if (i2c_fd < 0) {
        fprintf(stderr, "pocket-inputd: failed to open %s\n", DEV_STICK_I2C);
        sunxi_gpio_close();
        return 1;
    }

    if (uinput_pad_create(&g_pad, keys, nkeys) < 0) {
        fprintf(stderr, "pocket-inputd: failed to create uinput device\n");
        i2c_stick_close(i2c_fd);
        sunxi_gpio_close();
        return 1;
    }

    /* Edge interrupts after the pins are inputs (requesting one muxes the pin
     * to its interrupt function; nothing may rewrite the config afterwards). */
    int n_irq = 0, n_polled = 0;
    gpio_irq_open();
    for (int i = 0; i < PIN_COUNT; ++i) {
        g_ps[i].fd = getenv("POCKET_INPUTD_NO_IRQ") ? -1 : gpio_irq_request(g_pins[i].gpio);
        if (g_ps[i].fd >= 0) ++n_irq;
        else ++n_polled;
    }
    fprintf(stderr, "pocket-inputd: %d pins on edge interrupts, %d polled\n", n_irq, n_polled);

    hk_init(emit_pin, emit_key);
    side_switch_init(emit_side);
    apply_conf(1);
    run_watch_open();
    port_state(now_ms());

    struct pollfd pfd[5 + PIN_COUNT];
    int pin_of[5 + PIN_COUNT];
    int nfds = 0;
    pfd[nfds].fd = jack_open(); pin_of[nfds++] = -1;
    pfd[nfds].fd = run_watch_fd(); pin_of[nfds++] = -2;
    int power = nfds;   /* the power button, while a port runs */
    pfd[nfds].fd = port_rest_fd(); pin_of[nfds++] = -3;
    pfd[nfds].fd = g_pad.fd; pin_of[nfds++] = -4;
    int page = nfds;    /* "Check the controls" */
    pfd[nfds].fd = -1; pin_of[nfds++] = -5;
    for (int i = 0; i < PIN_COUNT; ++i)
        if (g_ps[i].fd >= 0) { pfd[nfds].fd = g_ps[i].fd; pin_of[nfds++] = i; }
    for (int i = 0; i < nfds; ++i) pfd[i].events = POLLIN;

    long now = now_ms(), next_btn = now, next_stick = now, next_watch = now + NOWATCH_MS;
    for (int i = 0; i < PIN_COUNT; ++i) g_ps[i].prev = (i == PIN_FN) ? -1 : 0;
    for (int i = 0; i < PIN_COUNT; ++i) scan_pin(i, now);
    int screen_off = run_watch_flag(RW_SCREEN_OFF);

    while (g_running) {
        now = now_ms();
        if (g_reload) { g_reload = 0; apply_conf(0); }
        if (g_resync) {   /* back from SIGSTOP (suspend): drop stale edges, read the levels */
            g_resync = 0;
            for (int i = 0; i < PIN_COUNT; ++i) {
                int fell, rose;
                if (g_ps[i].fd >= 0) gpio_irq_drain(g_ps[i].fd, &fell, &rose);
                scan_pin(i, now);
            }
            run_watch_refresh();
        }
        if (run_watch_fd() < 0 && now >= next_watch) { run_watch_refresh(); next_watch = now + NOWATCH_MS; }
        port_state(now);
        pad_test_check(run_watch_flag(RW_PADTEST), now);
        quiet_check();
        hk_set_game(run_watch_flag(RW_GAME));
        if (run_watch_flag(RW_SCREEN_OFF) != screen_off) {
            screen_off = !screen_off;
            if (screen_off) zero_sticks();
            next_stick = now;
        }
        int active = now - g_btn_at < ACTIVE_MS;

        if (n_polled && now >= next_btn) {
            int held = 0;
            for (int i = 0; i < PIN_COUNT; ++i)
                if (g_ps[i].fd < 0) { scan_pin(i, now); held |= (i != PIN_FN && g_ps[i].prev); }
            next_btn = now + ((active || held) ? FAST_MS : BTN_IDLE_MS);
        }

        int sticks_on = !screen_off && (!g_quiet || pad_test_on());
        if (sticks_on && now >= next_stick && pad_test_on()) {
            test_sticks(i2c_fd, now);
            next_stick = now + pad_test_stick_ms(now);
        } else if (sticks_on && now >= next_stick) {
            poll_stick(i2c_fd, DEV_STICK_ADDR_L, &g_conf.left, ABS_X, ABS_Y, &g_lx, &g_ly, now);
            poll_stick(i2c_fd, DEV_STICK_ADDR_R, &g_conf.right, ABS_RX, ABS_RY, &g_rx, &g_ry, now);
            int fast = g_lx || g_ly || g_rx || g_ry || now - g_stick_at < ACTIVE_MS;
            int game = run_watch_flag(RW_GAME) || port_watchdog_active();
            next_stick = now + (fast ? FAST_MS : game ? STICK_GAME_MS : STICK_IDLE_MS);
        }

        long release = debounce_tick(now);
        hk_tick(now);
        long wait = min_wait(hk_deadline(now), side_switch_tick(now));
        wait = min_wait(wait, release);
        wait = min_wait(wait, jack_tick());
        wait = min_wait(wait, watchdog());
        wait = min_wait(wait, port_levels_tick(g_emitted[0], g_emitted[1], now));
        wait = min_wait(wait, port_rest_tick(now));
        wait = min_wait(wait, rumble_tick(now));
        if (quiet_now() != g_quiet) wait = 0;   /* the side switch just moved: once more round */
        pfd[power].fd = port_rest_fd();
        pfd[page].fd = pad_test_fd();
        if (g_dirty) { uinput_pad_sync(&g_pad); g_dirty = 0; }

        if (sticks_on) wait = min_wait(wait, next_stick > now ? next_stick - now : 0);
        if (n_polled) wait = min_wait(wait, next_btn > now ? next_btn - now : 0);
        if (run_watch_fd() < 0) wait = min_wait(wait, next_watch > now ? next_watch - now : 0);

        for (int i = 0; i < nfds; ++i) pfd[i].revents = 0;
        int n = poll(pfd, (nfds_t)nfds, (int)wait);   /* poll() skips negative fds */
        if (n < 0) {
            if (errno != EINTR) { perror("pocket-inputd: poll"); break; }
            continue;
        }
        if (n == 0) continue;
        now = now_ms();
        for (int i = 0; i < nfds; ++i) {
            if (!(pfd[i].revents & (POLLIN | POLLERR | POLLHUP))) continue;
            if (pin_of[i] == -1) { jack_read(); sync_merged(); }
            else if (pin_of[i] == -2) run_watch_refresh();
            else if (pin_of[i] == -3) port_rest_read(now);
            else if (pin_of[i] == -4) read_pad(now);
            else if (pin_of[i] == -5) pad_test_stop();
            else irq_pin(pin_of[i], now);
        }
    }

    for (int i = 0; i < PIN_COUNT; ++i) if (g_ps[i].fd >= 0) close(g_ps[i].fd);
    gpio_irq_close();
    port_rest_active(0, now_ms());   /* never leave a port standing in the dark */
    port_side_active(0);
    port_levels_active(0);
    pad_test_stop();
    rumble_stop();
    run_watch_close();
    jack_close();
    uinput_pad_destroy(&g_pad);
    i2c_stick_close(i2c_fd);
    sunxi_gpio_close();
    return 0;
}
