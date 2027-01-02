/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_library.h"
#include "domains/games/retroarch.h"

#include <string.h>
#include <strings.h>

#define C(r, g, b) {r, g, b, 255}

/* The order of this table is the order of the shelf (user decision 2027-01-01): handhelds, then consoles, then the rest;
 * in each group by company (a to z), a company's machines oldest first. Nothing keeps a place in it.
 *
 * ES-DE system names verified against ES-DE's es_systems.xml (linux). Extension
 * lists are ES-DE's, filtered to what the chosen core can load. A core is only
 * "ready" when its .so is found (retroarch.c find_core); PocketOS ships no cores
 * in the image yet, so they come from /mnt/SD1/cores or POCKET_LIBRETRO_CORES. */
static const game_console_t CONSOLES[GAMES_CON_COUNT] = {
    /* Handhelds: Atari, Bandai, Nintendo, Sega, SNK, Sony. */
    {"atarilynx", "LYNX", "Atari Lynx", "LYNX", "Handy", "handy_libretro.so",
     ".lnx|.lyx|.o", GAME_LAUNCH_LIBRETRO, C(200, 130, 40)},
    {"wonderswan", "WS", "WonderSwan", "", "Beetle Cygne", "mednafen_wswan_libretro.so",
     ".ws|.pc2|.zip", GAME_LAUNCH_LIBRETRO, C(80, 140, 200)},
    {"wonderswancolor", "WSC", "WonderSwan Color", "", "Beetle Cygne", "mednafen_wswan_libretro.so",
     ".wsc|.ws|.pc2|.zip", GAME_LAUNCH_LIBRETRO, C(90, 150, 210)},
    {"gb", "GB", "Game Boy", "", "Gambatte", "gambatte_libretro.so",
     ".gb|.gbc|.dmg|.zip", GAME_LAUNCH_LIBRETRO, C(110, 148, 68)},
    {"gbc", "GBC", "Game Boy Color", "", "Gambatte", "gambatte_libretro.so",
     ".gbc|.gb|.dmg|.zip", GAME_LAUNCH_LIBRETRO, C(0, 184, 148)},
    {"gba", "GBA", "Game Boy Advance", "", "mGBA", "mgba_libretro.so",
     ".gba|.agb|.gb|.gbc|.zip", GAME_LAUNCH_LIBRETRO, C(91, 79, 207)},
    {"nds", "NDS", "Nintendo DS", "DS", "melonDS DS", "melondsds_libretro.so",
     ".nds|.zip", GAME_LAUNCH_LIBRETRO, C(150, 160, 175)},
    {"gamegear", "GG", "Sega Game Gear", "GG", "Genesis Plus GX", "genesis_plus_gx_libretro.so",
     ".gg|.bin|.zip", GAME_LAUNCH_LIBRETRO, C(50, 110, 190)},
    {"ngp", "NGP", "Neo Geo Pocket", "NEOGEOPOCKET", "Beetle NeoPop", "mednafen_ngp_libretro.so",
     ".ngp|.ngc|.ngpc|.npc|.zip", GAME_LAUNCH_LIBRETRO, C(180, 60, 90)},
    {"ngpc", "NGPC", "Neo Geo Pocket Color", "", "Beetle NeoPop", "mednafen_ngp_libretro.so",
     ".ngc|.ngp|.ngpc|.npc|.zip", GAME_LAUNCH_LIBRETRO, C(190, 70, 100)},
    {"psp", "PSP", "Sony PSP", "PLAYSTATIONPORTABLE", "PPSSPP", "ppsspp_libretro.so",
     ".iso|.cso|.chd|.pbp|.elf|.prx", GAME_LAUNCH_LIBRETRO, C(70, 100, 170)},
    /* Consoles: Atari, NEC, Nintendo, Sega, SNK, Sony. */
    {"atari2600", "2600", "Atari 2600", "A2600", "Stella 2014", "stella2014_libretro.so",
     ".a26|.bin|.zip", GAME_LAUNCH_LIBRETRO, C(190, 120, 50)},
    {"atari7800", "7800", "Atari 7800", "A7800", "ProSystem", "prosystem_libretro.so",
     ".a78|.bin", GAME_LAUNCH_LIBRETRO, C(170, 110, 60)},
    {"pcengine", "PCE", "PC Engine", "PCE|TG16", "Beetle PCE Fast", "mednafen_pce_fast_libretro.so",
     ".pce|.sgx|.cue|.ccd|.chd|.m3u|.zip", GAME_LAUNCH_LIBRETRO, C(232, 120, 40)},
    {"pcenginecd", "PCECD", "PC Engine CD", "PCECD|TGCD", "Beetle PCE Fast", "mednafen_pce_fast_libretro.so",
     ".cue|.ccd|.chd|.m3u", GAME_LAUNCH_LIBRETRO, C(220, 100, 50)},
    {"nes", "NES", "Nintendo NES", "FC|FAMICOM", "Nestopia UE", "nestopia_libretro.so",
     ".nes|.unf|.unif|.fds|.zip", GAME_LAUNCH_LIBRETRO, C(224, 79, 68)},
    {"fds", "FDS", "Famicom Disk System", "", "Nestopia UE", "nestopia_libretro.so",
     ".fds|.nes|.unf|.unif|.zip", GAME_LAUNCH_LIBRETRO, C(214, 96, 60)},
    {"snes", "SNES", "Super Nintendo", "SUPERNINTENDO", "Snes9x", "snes9x_libretro.so",
     ".sfc|.smc|.swc|.fig|.bs|.st|.zip", GAME_LAUNCH_LIBRETRO, C(124, 92, 230)},
    {"n64", "N64", "Nintendo 64", "NINTENDO64", "Mupen64Plus-Next", "mupen64plus_next_libretro.so",
     ".z64|.n64|.v64|.zip", GAME_LAUNCH_LIBRETRO, C(60, 150, 90)},
    {"sg-1000", "SG1000", "Sega SG-1000", "SG1000", "Genesis Plus GX", "genesis_plus_gx_libretro.so",
     ".sg|.bin|.zip", GAME_LAUNCH_LIBRETRO, C(40, 80, 170)},
    {"mastersystem", "SMS", "Sega Master System", "SMS", "Genesis Plus GX", "genesis_plus_gx_libretro.so",
     ".sms|.sg|.bin|.zip", GAME_LAUNCH_LIBRETRO, C(30, 90, 200)},
    {"megadrive", "MD", "Mega Drive", "MD|MEGA_DRIVE", "Genesis Plus GX", "genesis_plus_gx_libretro.so",
     ".md|.gen|.smd|.mdx|.68k|.bin|.zip", GAME_LAUNCH_LIBRETRO, C(59, 91, 219)},
    {"genesis", "GEN", "Sega Genesis", "", "Genesis Plus GX", "genesis_plus_gx_libretro.so",
     ".md|.gen|.smd|.mdx|.68k|.bin|.zip", GAME_LAUNCH_LIBRETRO, C(66, 84, 200)},
    {"segacd", "SCD", "Sega CD", "MEGACD|SEGA_CD", "Genesis Plus GX", "genesis_plus_gx_libretro.so",
     ".cue|.chd|.iso|.m3u|.bin", GAME_LAUNCH_LIBRETRO, C(60, 100, 210)},
    {"sega32x", "32X", "Sega 32X", "32X", "PicoDrive", "picodrive_libretro.so",
     ".32x|.md|.smd|.bin|.zip", GAME_LAUNCH_LIBRETRO, C(70, 70, 190)},
    {"saturn", "SAT", "Sega Saturn", "SATURNJP|SEGASATURN", "YabaSanshiro", "yabasanshiro_libretro.so",
     ".cue|.chd|.ccd|.mds|.iso", GAME_LAUNCH_LIBRETRO, C(70, 90, 160)},
    {"dreamcast", "DC", "Sega Dreamcast", "DC", "Flycast", "flycast_libretro.so",
     ".chd|.gdi|.cdi|.cue|.m3u|.elf", GAME_LAUNCH_LIBRETRO, C(80, 130, 200)},
    {"neogeo", "NEOGEO", "Neo Geo", "NEO-GEO", "FBNeo", "fbneo_libretro.so",
     ".zip|.7z", GAME_LAUNCH_LIBRETRO, C(200, 60, 60)},
    {"psx", "PSX", "PlayStation", "PS1|PS|PSONE", "PCSX ReARMed", "pcsx_rearmed_libretro.so",
     ".cue|.chd|.pbp|.iso|.img|.mdf|.ccd|.m3u|.toc|.cbn|.bin", GAME_LAUNCH_LIBRETRO, C(45, 127, 249)},
    /* Arcade. Capcom boards are their own systems (user decision 2026-12-12: separate folders, you sort the romsets
     * yourself); all run on FBNeo like neogeo. */
    {"cps1", "CPS1", "Capcom CPS-1", "CPS-1", "FBNeo", "fbneo_libretro.so",
     ".zip|.7z", GAME_LAUNCH_LIBRETRO, C(60, 110, 210)},
    {"cps2", "CPS2", "Capcom CPS-2", "CPS-2", "FBNeo", "fbneo_libretro.so",
     ".zip|.7z", GAME_LAUNCH_LIBRETRO, C(70, 140, 220)},
    {"cps3", "CPS3", "Capcom CPS-3", "CPS-3", "FBNeo", "fbneo_libretro.so",
     ".zip|.7z", GAME_LAUNCH_LIBRETRO, C(90, 90, 200)},
    {"fbneo", "FBNEO", "FinalBurn Neo", "FBA|FBALPHA|FINALBURNNEO", "FBNeo", "fbneo_libretro.so",
     ".zip|.7z", GAME_LAUNCH_LIBRETRO, C(222, 140, 24)},
    {"mame", "MAME", "MAME", "MAME2003", "MAME 2003-Plus", "mame2003_plus_libretro.so",
     ".zip", GAME_LAUNCH_LIBRETRO, C(210, 130, 30)},
    {"arcade", "ARCADE", "Arcade", "", "FBNeo", "fbneo_libretro.so",
     ".zip|.7z", GAME_LAUNCH_LIBRETRO, C(232, 148, 18)},
    /* What is no machine. The user's own PICO-8 takes over when it is on the card (games_pico8.c). */
    {"pico8", "PICO-8", "PICO-8", "PICO-8|P8", "FAKE-08", "fake08_libretro.so",
     ".p8|.png", GAME_LAUNCH_LIBRETRO, C(220, 70, 110)},
    {"ports", "PORTS", "Ports", "PORTMASTER", "PortMaster", NULL,
     ".sh", GAME_LAUNCH_PORT, C(60, 160, 110)},
};

const game_console_t *games_lib_console(int con_idx) {
    if (con_idx < 0 || con_idx >= GAMES_CON_COUNT) con_idx = 0;
    return &CONSOLES[con_idx];
}

static int in_list(const char *list, const char *name) {
    const char *p = list;
    size_t n = strlen(name);
    while (p && *p) {
        const char *bar = strchr(p, '|');
        size_t len = bar ? (size_t)(bar - p) : strlen(p);
        if (len == n && strncasecmp(p, name, n) == 0) return 1;
        p = bar ? bar + 1 : NULL;
    }
    return 0;
}

int games_sys_find(const char *dirname) {
    if (!dirname || !dirname[0]) return -1;
    for (int c = 0; c < GAMES_CON_COUNT; ++c)
        if (strcasecmp(dirname, CONSOLES[c].folder) == 0) return c;
    for (int c = 0; c < GAMES_CON_COUNT; ++c)
        if (in_list(CONSOLES[c].aliases, dirname)) return c;
    return -1;
}

int games_lib_core_ready(int con_idx) {
    const game_console_t *c = games_lib_console(con_idx);
    if (c->launch != GAME_LAUNCH_LIBRETRO || !c->core_so) return 0;
    return retroarch_status(c->core_so) == RA_READY;
}
