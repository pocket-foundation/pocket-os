/* SPDX-License-Identifier: AGPL-3.0-only */
/* The version of each emulator core in this image, for Emulation settings > Systems.
 * What the cores say about themselves (retro_get_system_info), tidied by hand: Flycast
 * reports 0.0.0 and MAME 2003-Plus nothing (it has no version numbers: the start of its
 * commit). A table, so no core has to be loaded to show a list. The last column is the
 * version our package builds: scripts/check-architecture.sh fails when a core was
 * updated and its line here was not. */
#include "domains/games/games_library.h"

#include <string.h>

static const struct { const char *so, *version, *pin; } CORES[] = {
    {"mgba_libretro.so", "0.11.0", "1cf9aba08f86"},
    {"gambatte_libretro.so", "0.5.0", "b14881d382d2"},
    {"nestopia_libretro.so", "2.0.0", "d613c2c38f6d"},
    {"snes9x_libretro.so", "1.63", "204ea1c0b851"},
    {"genesis_plus_gx_libretro.so", "1.7.4", "51348f65738b"},
    {"picodrive_libretro.so", "2.05", "1890c2932234"},
    {"mednafen_pce_fast_libretro.so", "1.31.0", "2e08e70fdb55"},
    {"pcsx_rearmed_libretro.so", "r26", "921faa093e58"},
    {"ppsspp_libretro.so", "2.0.2", "2.0.2"},
    {"flycast_libretro.so", "2.7", "v2.7"},
    {"mednafen_ngp_libretro.so", "1.29.0", "a50d5ac288a8"},
    {"mednafen_wswan_libretro.so", "0.9.35.1", "4b01295838ea"},
    {"stella2014_libretro.so", "3.9.3", "7d1361e407e6"},
    {"prosystem_libretro.so", "1.3e", "8a88014287c7"},
    {"handy_libretro.so", "0.97", "bc55d462f0b2"},
    {"fbneo_libretro.so", "1.0.0.03", "20b552525a5f"},
    {"mupen64plus_next_libretro.so", "3.0", "8623e490a877"},
    {"fake08_libretro.so", "0.0.2.20a", "814991a2571a"},
    {"yabasanshiro_libretro.so", "3.4.2", "848ad362e946"},
    {"melondsds_libretro.so", "1.4.0", "1.4.0"},
    {"mame2003_plus_libretro.so", "a4df20a", "a4df20aee7e1"},
};

const char *games_core_version(const char *so) {
    for (size_t i = 0; so && i < sizeof(CORES) / sizeof(CORES[0]); ++i)
        if (strcmp(so, CORES[i].so) == 0) return CORES[i].version;
    return "";
}
