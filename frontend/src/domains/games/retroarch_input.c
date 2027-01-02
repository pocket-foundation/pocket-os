/* SPDX-License-Identifier: AGPL-3.0-only */
#include "domains/games/retroarch_input.h"
#include "domains/games/retroarch_abi.h"
#include "domains/games/retroarch_duo.h"
#include "domains/games/retroarch_turbo.h"

#include <SDL.h>
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>

/* Stick as D-pad: a direction turns on past half deflection and off again
 * under 35 %, per axis, so a diagonal (both axes ~70 %) holds both directions
 * and a stick resting near the threshold does not chatter. */
#define MIRROR_ON  16384
#define MIRROR_OFF 11468

/* Systems without an analog stick on any of their pads (games_systems.c folder names, never the short label):
 * the stick always mirrors the D-pad, even when the core reads the analog
 * device for something else (mGBA's gyro / tilt emulation reads it). PS1,
 * arcade, ports and anything not listed trust the core instead. */
static const char *const DIGITAL[] = {
    "gb", "gbc", "gba", "nes", "fds", "snes", "mastersystem", "sg-1000", "megadrive", "genesis",
    "gamegear", "sega32x", "segacd", "pcengine", "pcenginecd", "ngp", "ngpc", "wonderswan",
    "wonderswancolor", "atari2600", "atari7800", "atarilynx", "neogeo", "cps1", "cps2", "cps3", "pico8",
};

static int16_t g_pad[16];
static unsigned g_held;        /* bit per button: down since before the game went on, not shown to it */
static int16_t g_axis[4];      /* left x, y, right x, y: -32767..32767, +y down (libretro's too) */
/* What the core reads: only finished values, an N64 game reads them from a thread of its own while we poll. */
static int16_t g_pad_out[16], g_axis_out[4];
/* Pads with a second pair of shoulder buttons and stick clicks. Others never see them:
 * some of those cores use the ids for something else (coins, a light sensor). */
static const char *const SHOULDERS[] = {"psx", "dreamcast", "n64", "saturn", "nds"};
/* Pads with two buttons: the emulators make X and Y a turbo of their own there, which nothing on the screen tells. */
static const char *const TWO[] = {"gb", "gbc", "gba", "nes", "fds"};
static int     g_two;
static int     g_turbo_btn = 13;   /* the pad's F1 (main_input.c table) */
#define F2_BTN 14                  /* two screens: slides, and L2 touches like R2; while F2 has another job L2 slides (ra_duo_f2()) */
static int     g_l2r2;
static int     g_digital;      /* the system has no stick: always mirror */
static int     g_analog;       /* the core read the left stick this session: never mirror */
static int     g_dir[4];       /* mirrored up, down, left, right (hysteresis state) */

#define DIRS (1u << LR_UP | 1u << LR_DOWN | 1u << LR_LEFT | 1u << LR_RIGHT)
void ra_in_stopped(void) { g_held = 0xFFFFu & ~DIRS; ra_turbo_stopped(); ra_duo_stopped(); }
void ra_in_turbo_key(int f) { g_turbo_btn = f ? 12 + f : -1; }

static void hide_held(void) {
    for (int i = 0; g_held && i < 16; ++i) {
        if (!(g_held >> i & 1u)) continue;
        if (g_pad[i]) g_pad[i] = 0; else g_held &= ~(1u << i);   /* let go: from now on it is the game's */
    }
}

static void turbo_keys(void) {
    ra_turbo_begin(1u << LR_A | 1u << LR_B | 1u << LR_L | 1u << LR_R | (g_two ? 0 : 1u << LR_X | 1u << LR_Y) | (g_l2r2 ? 1u << LR_R2 | (ra_duo_on() ? 0u : 1u << LR_L2) : 0u));
}

void ra_in_begin(const char *system) {
    ra_in_stopped();
    memset(g_pad, 0, sizeof(g_pad)); memset(g_axis, 0, sizeof(g_axis)); memset(g_dir, 0, sizeof(g_dir));
    memset(g_pad_out, 0, sizeof(g_pad_out)); memset(g_axis_out, 0, sizeof(g_axis_out));
    g_analog = 0; g_digital = 0; g_l2r2 = 0; g_two = 0;
    for (size_t i = 0; system && i < sizeof(SHOULDERS) / sizeof(SHOULDERS[0]); ++i)
        if (strcmp(system, SHOULDERS[i]) == 0) g_l2r2 = 1;
    for (size_t i = 0; system && i < sizeof(DIGITAL) / sizeof(DIGITAL[0]); ++i)
        if (strcmp(system, DIGITAL[i]) == 0) g_digital = 1;
    for (size_t i = 0; system && i < sizeof(TWO) / sizeof(TWO[0]); ++i)
        if (strcmp(system, TWO[i]) == 0) g_two = 1;
    ra_duo_begin(0);
    turbo_keys();
}

/* One pad in the first port. Only for a core that starts with nothing plugged in (Flycast: no pad,
 * and no memory card either, it sits in the pad); the others have their own default. */
void ra_in_plug(void *dl, const char *core_so) {
    void (*set)(unsigned, unsigned);
    *(void **)&set = dlsym(dl, "retro_set_controller_port_device");
    if (set && core_so && !strncmp(core_so, "flycast", 7)) for (unsigned p = 0; p < 4; ++p) set(p, p == 0);   /* 1 = joypad, 0 = none */
    if (core_so && !strncmp(core_so, "melondsds", 9)) { g_l2r2 = 1; ra_duo_begin(1); turbo_keys(); }   /* two screens: L2 and R2 are ours (retroarch_duo.h) */
}

static void hand_over(void) {
    for (int i = 0; i < 16; ++i) __atomic_store_n(&g_pad_out[i], g_pad[i], __ATOMIC_RELAXED);
    for (int i = 0; i < 4; ++i) __atomic_store_n(&g_axis_out[i], g_axis[i], __ATOMIC_RELAXED);
}

static int hyst(int on, int v) { return on ? v > MIRROR_OFF : v > MIRROR_ON; }

static void mirror(void) {
    if (g_analog && !g_digital) { memset(g_dir, 0, sizeof(g_dir)); return; }
    int x = g_axis[0], y = g_axis[1];
    g_dir[0] = hyst(g_dir[0], -y); g_dir[1] = hyst(g_dir[1], y);
    g_dir[2] = hyst(g_dir[2], -x); g_dir[3] = hyst(g_dir[3], x);
    g_pad[LR_UP] |= (int16_t)g_dir[0]; g_pad[LR_DOWN] |= (int16_t)g_dir[1];   /* OR: D-pad and stick together */
    g_pad[LR_LEFT] |= (int16_t)g_dir[2]; g_pad[LR_RIGHT] |= (int16_t)g_dir[3];
}

static int16_t axis(SDL_Joystick *j, int a) {
    int v = SDL_JoystickGetAxis(j, a);
    return (int16_t)(v < -32767 ? -32767 : v);
}

void ra_in_poll(void) {
    int turbo = 0, f2 = 0;
    memset(g_pad, 0, sizeof(g_pad));
    memset(g_axis, 0, sizeof(g_axis));
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    if (k) {
        if (k[SDL_SCANCODE_UP])    g_pad[LR_UP] = 1;
        if (k[SDL_SCANCODE_DOWN])  g_pad[LR_DOWN] = 1;
        if (k[SDL_SCANCODE_LEFT])  g_pad[LR_LEFT] = 1;
        if (k[SDL_SCANCODE_RIGHT]) g_pad[LR_RIGHT] = 1;
        if (k[SDL_SCANCODE_Z] || k[SDL_SCANCODE_RETURN]) g_pad[LR_A] = 1;
        if (k[SDL_SCANCODE_X])     g_pad[LR_B] = 1;
        if (k[SDL_SCANCODE_C])     g_pad[LR_X] = 1;
        if (k[SDL_SCANCODE_V])     g_pad[LR_Y] = 1;
        if (k[SDL_SCANCODE_Q])     g_pad[LR_L] = 1;
        if (k[SDL_SCANCODE_E])     g_pad[LR_R] = 1;
        if (k[SDL_SCANCODE_M] || k[SDL_SCANCODE_RSHIFT]) g_pad[LR_START] = 1;
        if (k[SDL_SCANCODE_TAB] || k[SDL_SCANCODE_BACKSPACE]) g_pad[LR_SELECT] = 1;
        if (ra_duo_on()) {   /* no pad on the desktop: F2 looks at the other screen, I J K L aim, A (L2) and S (R2) touch */
            g_pad[LR_L2] = k[SDL_SCANCODE_A]; f2 = k[SDL_SCANCODE_F2]; g_pad[LR_R2] = k[SDL_SCANCODE_S];
            g_axis[2] = (int16_t)((k[SDL_SCANCODE_L] - k[SDL_SCANCODE_J]) * 22000); g_axis[3] = (int16_t)((k[SDL_SCANCODE_K] - k[SDL_SCANCODE_I]) * 22000);
        }
        turbo = g_turbo_btn > 0 && k[g_turbo_btn == 13 ? SDL_SCANCODE_F1 : SDL_SCANCODE_F2];
    }
    static const int bm[12][2] = {{0,LR_B},{1,LR_A},{2,LR_X},{3,LR_Y},{4,LR_L},{5,LR_R},{8,LR_SELECT},{9,LR_START},
                                  {6,LR_L2},{7,LR_R2},{11,LR_L3},{12,LR_R3}};
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        SDL_Joystick *j = SDL_JoystickFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
        if (!j) continue;   /* only the pads main.c opened */
        Uint8 hat = SDL_JoystickGetHat(j, 0);
        g_pad[LR_UP] |= (hat & SDL_HAT_UP) != 0; g_pad[LR_DOWN] |= (hat & SDL_HAT_DOWN) != 0;
        g_pad[LR_LEFT] |= (hat & SDL_HAT_LEFT) != 0; g_pad[LR_RIGHT] |= (hat & SDL_HAT_RIGHT) != 0;
        for (int b = 0; b < (g_l2r2 ? 12 : 8); ++b) if (SDL_JoystickGetButton(j, bm[b][0])) g_pad[bm[b][1]] = 1;
        if (g_turbo_btn > 0 && SDL_JoystickGetButton(j, g_turbo_btn)) turbo = 1;
        if (ra_duo_on() && SDL_JoystickGetButton(j, F2_BTN)) f2 = 1;
        /* pocket-inputd: ABS_X, ABS_Y, ABS_RX, ABS_RY = axes 0..3 (dead zone applied there);
         * the most deflected pad wins per axis. */
        int n = SDL_JoystickNumAxes(j);
        for (int a = 0; a < 4 && a < n; ++a) {
            int16_t v = axis(j, a);
            if (abs(v) > abs(g_axis[a])) g_axis[a] = v;
        }
    }
    if (g_two) g_pad[LR_X] = g_pad[LR_Y] = 0;
    if (ra_duo_on() && ra_duo_f2()) { g_pad[LR_R2] |= g_pad[LR_L2]; g_pad[LR_L2] = (int16_t)f2; }   /* from here on "L2" is the slide, "R2" the touch */
    hide_held();
    ra_turbo_pad(g_pad, turbo);
    ra_duo_pad(g_pad, g_axis[2], g_axis[3]);
    mirror();
    hand_over();
}

int16_t ra_in_state(unsigned port, unsigned dev, unsigned idx, unsigned id) {
    if (port != 0) return 0;
    dev &= RETRO_DEVICE_MASK;
    if (dev == RETRO_DEVICE_JOYPAD) return id < 16 ? __atomic_load_n(&g_pad_out[id], __ATOMIC_RELAXED) : 0;
    if (dev == RETRO_DEVICE_ANALOG && idx <= RETRO_DEVICE_INDEX_ANALOG_RIGHT && id <= RETRO_DEVICE_ID_ANALOG_Y) {
        if (idx == RETRO_DEVICE_INDEX_ANALOG_LEFT && !g_analog) {
            g_analog = 1;   /* the core has a use for the stick: stop mirroring from the next poll */
            if (!g_digital) memset(g_dir, 0, sizeof(g_dir));
        }
        return __atomic_load_n(&g_axis_out[idx * 2 + id], __ATOMIC_RELAXED);
    }
    if (dev == RETRO_DEVICE_POINTER && idx == 0 && ra_duo_on()) return ra_duo_pointer(id);
    return 0;
}
