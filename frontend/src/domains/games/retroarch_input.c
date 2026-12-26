/* SPDX-License-Identifier: AGPL-3.0-only */
#include "domains/games/retroarch_input.h"
#include "domains/games/retroarch_abi.h"

#include <SDL.h>
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>

/* Stick as D-pad: a direction turns on past half deflection and off again
 * under 35 %, per axis, so a diagonal (both axes ~70 %) holds both directions
 * and a stick resting near the threshold does not chatter. */
#define MIRROR_ON  16384
#define MIRROR_OFF 11468

/* Systems without an analog stick on any of their pads (games_systems.c tags):
 * the stick always mirrors the D-pad, even when the core reads the analog
 * device for something else (mGBA's gyro / tilt emulation reads it). PS1,
 * arcade, ports and anything not listed trust the core instead. */
static const char *const DIGITAL[] = {
    "gb", "gbc", "gba", "nes", "fds", "snes", "sfc", "mastersystem", "sg-1000", "megadrive", "genesis",
    "gamegear", "sega32x", "segacd", "pcengine", "pcenginecd", "ngp", "ngpc", "wonderswan",
    "wonderswancolor", "atari2600", "atari7800", "atarilynx", "neogeo", "cps1", "cps2", "cps3",
};

static int16_t g_pad[16];
static unsigned g_held;        /* bit per button: down since before the game went on, not shown to it */
static int16_t g_axis[4];      /* left x, y, right x, y: -32767..32767, +y down (libretro's too) */
/* Pads with a second pair of shoulder buttons and stick clicks. Others never see them:
 * some of those cores use the ids for something else (coins, a light sensor). */
static const char *const SHOULDERS[] = {"psx", "dreamcast"};
static int     g_l2r2;
static int     g_digital;      /* the system has no stick: always mirror */
static int     g_analog;       /* the core read the left stick this session: never mirror */
static int     g_dir[4];       /* mirrored up, down, left, right (hysteresis state) */

#define DIRS (1u << LR_UP | 1u << LR_DOWN | 1u << LR_LEFT | 1u << LR_RIGHT)
void ra_in_stopped(void) { g_held = 0xFFFFu & ~DIRS; }

static void hide_held(void) {
    for (int i = 0; g_held && i < 16; ++i) {
        if (!(g_held >> i & 1u)) continue;
        if (g_pad[i]) g_pad[i] = 0; else g_held &= ~(1u << i);   /* let go: from now on it is the game's */
    }
}

void ra_in_begin(const char *con_tag) {
    ra_in_stopped();
    memset(g_pad, 0, sizeof(g_pad)); memset(g_axis, 0, sizeof(g_axis)); memset(g_dir, 0, sizeof(g_dir));
    g_analog = 0; g_digital = 0; g_l2r2 = 0;
    for (size_t i = 0; con_tag && i < sizeof(SHOULDERS) / sizeof(SHOULDERS[0]); ++i)
        if (strcmp(con_tag, SHOULDERS[i]) == 0) g_l2r2 = 1;
    for (size_t i = 0; con_tag && i < sizeof(DIGITAL) / sizeof(DIGITAL[0]); ++i)
        if (strcmp(con_tag, DIGITAL[i]) == 0) g_digital = 1;
}

/* One pad in the first port. Only for a core that starts with nothing plugged in (Flycast: no pad,
 * and no memory card either, it sits in the pad); the others have their own default. */
void ra_in_plug(void *dl, const char *core_so) {
    void (*set)(unsigned, unsigned);
    *(void **)&set = dlsym(dl, "retro_set_controller_port_device");
    if (set && core_so && !strncmp(core_so, "flycast", 7)) for (unsigned p = 0; p < 4; ++p) set(p, p == 0);   /* 1 = joypad, 0 = none */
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
        /* pocket-inputd: ABS_X, ABS_Y, ABS_RX, ABS_RY = axes 0..3 (dead zone applied there);
         * the most deflected pad wins per axis. */
        int n = SDL_JoystickNumAxes(j);
        for (int a = 0; a < 4 && a < n; ++a) {
            int16_t v = axis(j, a);
            if (abs(v) > abs(g_axis[a])) g_axis[a] = v;
        }
    }
    hide_held();
    mirror();
}

int16_t ra_in_state(unsigned port, unsigned dev, unsigned idx, unsigned id) {
    if (port != 0) return 0;
    dev &= RETRO_DEVICE_MASK;
    if (dev == RETRO_DEVICE_JOYPAD) return id < 16 ? g_pad[id] : 0;
    if (dev == RETRO_DEVICE_ANALOG && idx <= RETRO_DEVICE_INDEX_ANALOG_RIGHT && id <= RETRO_DEVICE_ID_ANALOG_Y) {
        if (idx == RETRO_DEVICE_INDEX_ANALOG_LEFT && !g_analog) {
            g_analog = 1;   /* the core has a use for the stick: stop mirroring from the next poll */
            if (!g_digital) memset(g_dir, 0, sizeof(g_dir));
        }
        return g_axis[idx * 2 + id];
    }
    return 0;
}
