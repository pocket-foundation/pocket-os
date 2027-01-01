# libretro cores (Buildroot packages)

Status: **Live**. Source of truth: `os/package/libretro-*/` and `os/package/libretro-cores/`. The system -> core table the UI expects is `frontend/src/domains/games/games_systems.c` (see `docs/rom-layout.md`).

## How the cores fit in

- One Buildroot package per core: `os/package/libretro-<core>/{Config.in,<pkg>.mk,<pkg>.hash}`. Each is a Kconfig option `BR2_PACKAGE_LIBRETRO_<CORE>` in the **PocketOS Packages -> libretro cores** menu (`os/package/libretro-cores/Config.in`).
- Shared build helpers live in `os/package/libretro-cores/libretro-cores.mk` (it defines no package): `platform=unix`, target `CC/CXX/AR` on the make command line, `CFLAGS/CXXFLAGS/LDFLAGS` (Buildroot's `TARGET_*FLAGS` + `-mcpu=cortex-a53`) through the environment so the upstream `CFLAGS += ...` still apply, and `make clean` as a separate command before the build (AGENTS.md rule).
- Every core installs `<core>_libretro.so` to **`/usr/lib/libretro/`**. Buildroot's `target-finalize` strips it (`BR2_STRIP_strip=y`). **Exception: `fbneo` and `mame2003_plus`** are too big for the rootfs slot. They install (stripped) to `output/images/roms-partition/cores/` (`LIBRETRO_CORES_INSTALL_SD`), `scripts/build-image.sh` copies that tree into the p7 `roms.vfat` seed image, and `S06pocket-growroms` keeps `/cores` across the first-boot exFAT reformat. On the device they are in **`/mnt/SD1/cores`**, which `find_core` searches last. OTA packages carry them too: `scripts/build-update.sh` adds `cores/*.so` (checksummed in `sha256sums`) and `pocket-update apply` moves them into `/mnt/SD1/cores` before flipping the slot, so devices updated over the air get them without a PC.
- The UI loads cores in-process (`frontend/src/domains/games/retroarch.c`, `find_core`). Search order: `$POCKET_LIBRETRO_CORES`, `~/.config/retroarch/cores`, **`/usr/lib/libretro`**, `/usr/lib/aarch64-linux-gnu/libretro`, `/usr/share/libretro/cores`, `/mnt/SD1/cores`. A core in the image therefore wins over a copy in `/mnt/SD1/cores`; to test a newer core from the SD card, set `POCKET_LIBRETRO_CORES`.
- All cores below draw in software, except `ppsspp` and `flycast`, which draw with the GPU: the host answers `RETRO_ENVIRONMENT_SET_HW_RENDER` for OpenGL ES (`retroarch_hw.c`). It opens the vendor `libEGL` / `libGLESv2` when a core asks, gives it an off-screen picture (no window: the UI keeps the screen), and the GPU scales that picture into the hidden framebuffer page (`retroarch_show.c`, `docs/brick-pro-gpu.md`). The picture is read back only when the CPU needs it: a look drawn by the CPU (LCD, scanlines, bezel), the pause drawer, screenshots, state pictures. No rewind for such cores (a PSP state is tens of MB).
- PocketOS's own option defaults, and the options it hides because they cannot work here (other graphics systems, network play), are in `retroarch_opt.c`.
- CPU: Allwinner A133P = 4x Cortex-A53, AArch64. NEON (Advanced SIMD) is mandatory on AArch64, so no extra `-mfpu` flag exists or is needed. The ARM32-only options some upstream Makefiles use (`-mfpu=neon...`, `-marm`, fbneo `HAVE_NEON=1` -> `-mvectorize-with-neon-quad`, Cyclone/DrZ80 ARM32 asm) are **not** used.

## Cores

Pinned commits are the libretro `HEAD` on 2026-12-05. Sources are GitHub archives (`$(call github,libretro,<repo>,<sha>)`), except PicoDrive (git + submodules). `.so` sizes are after Buildroot strip, from `output/target/usr/lib/libretro/`.

| Package | Upstream repo @ commit | Core `.so` | Systems (`roms/<folder>`) | Licence (`_LICENSE`) | Build notes | Size |
| :--- | :--- | :--- | :--- | :--- | :--- | ---: |
| `libretro-mgba` | `libretro/mgba` @ `1cf9aba08f86` | `mgba_libretro.so` | gba | MPL-2.0 | CMake (fork has no `Makefile.libretro`): `BUILD_LIBRETRO=ON LIBMGBA_ONLY=ON SKIP_LIBRARY=ON`, no GL/frontends/deps, LTO off | 3.1 MiB |
| `libretro-gambatte` | `libretro/gambatte-libretro` @ `b14881d382d2` | `gambatte_libretro.so` | gb, gbc | GPL-2.0 | `Makefile.libretro` | 4.6 MiB |
| `libretro-nestopia` | `libretro/nestopia` @ `d613c2c38f6d` | `nestopia_libretro.so` | nes, fds | GPL-2.0+ | `libretro/Makefile` | 6.1 MiB |
| `libretro-snes9x` | `libretro/snes9x` @ `204ea1c0b851` | `snes9x_libretro.so` | snes | **Snes9x non-commercial** | `libretro/Makefile` | 2.6 MiB |
| `libretro-genesis-plus-gx` | `libretro/Genesis-Plus-GX` @ `51348f65738b` | `genesis_plus_gx_libretro.so` | mastersystem, sg-1000, megadrive, genesis, gamegear, segacd | **Genesis Plus GX non-commercial** | `Makefile.libretro` | 12.0 MiB |
| `libretro-picodrive` | `libretro/picodrive` @ `1890c2932234` (git, submodules) | `picodrive_libretro.so` | sega32x | **PicoDrive non-commercial** | `Makefile.libretro ARCH=aarch64` -> AArch64 SH2 dynarec (`use_sh2drc`); submodules emu2413, libchdr, dr_libs | 1.8 MiB |
| `libretro-beetle-pce-fast` | `libretro/beetle-pce-fast-libretro` @ `2e08e70fdb55` | `mednafen_pce_fast_libretro.so` | pcengine, pcenginecd | GPL-2.0 | `Makefile` | 4.3 MiB |
| `libretro-pcsx-rearmed` | `libretro/pcsx_rearmed` @ `921faa093e58` | `pcsx_rearmed_libretro.so` | psx | GPL-2.0+ | `Makefile.libretro ARCH=aarch64 DYNAREC=ari64 BUILTIN_GPU=neon NDRC_THREAD=1` (ari64 = the ARM64 recompiler; NEON GPU; dynarec on its own thread) | 1.6 MiB |
| `libretro-ppsspp` | `hrydgard/ppsspp` release 2.0.2 (`ppsspp-2.0.2.tar.xz`, holds the submodules) | `ppsspp_libretro.so` | psp | GPL-2.0+ | CMake `LIBRETRO=ON USING_GLES2=ON USE_SYSTEM_FFMPEG=ON`; links the vendor GLES libraries; nine patches (below) | 15.7 MiB + 15 MiB data |
| `libretro-flycast` | `flyinghead/flycast` v2.7 + the submodules it uses, pinned | `flycast_libretro.so` | dreamcast | GPL-2.0 | CMake `LIBRETRO=ON USE_GLES=ON USE_VULKAN=OFF`; links nothing of the GPU (looks the functions up); five patches | 33 MiB (mostly empty code cache, ~5 MB compressed) |
| `libretro-beetle-ngp` | `libretro/beetle-ngp-libretro` @ `a50d5ac288a8` | `mednafen_ngp_libretro.so` | ngp, ngpc | GPL-2.0 | `Makefile` | 0.4 MiB |
| `libretro-beetle-wswan` | `libretro/beetle-wswan-libretro` @ `4b01295838ea` | `mednafen_wswan_libretro.so` | wonderswan, wonderswancolor | GPL-2.0 | `Makefile` | 1.1 MiB |
| `libretro-stella2014` | `libretro/stella2014-libretro` @ `7d1361e407e6` | `stella2014_libretro.so` | atari2600 | GPL-2.0 | `Makefile` | 2.9 MiB |
| `libretro-prosystem` | `libretro/prosystem-libretro` @ `8a88014287c7` | `prosystem_libretro.so` | atari7800 | GPL-2.0 | `Makefile` | 0.2 MiB |
| `libretro-handy` | `libretro/libretro-handy` @ `bc55d462f0b2` | `handy_libretro.so` | atarilynx | Zlib | `Makefile` | 0.8 MiB |
| `libretro-mupen64plus-next` | `libretro/mupen64plus-libretro-nx` @ `8623e490a877` | `mupen64plus_next_libretro.so` | n64 | GPL-2.0 | `Makefile platform=arm64_cortex_a53_gles3` (ARM64 recompiler, GLideN64, OpenGL ES 3); links the vendor GLES libraries | 3.6 MiB |
| `libretro-yabasanshiro` | `libretro/yabause` branch `yabasanshiro` @ `848ad362e946` (the newest there is, checked 2026-12-31) | `yabasanshiro_libretro.so` | saturn | GPL-2.0 | `Makefile platform=arm64_cortex_a53_gles3` (ARM64 recompiler, OpenGL ES 3), `-flto`, no stack checks; needs a BIOS; six patches, see "Sega Saturn" below |
| `libretro-fake08` | `jtothebell/fake-08` @ `814991a2571a` + its Lua, pinned | `fake08_libretro.so` | pico8 | MIT | `platform/libretro/Makefile`; five patches (below) | 0.8 MiB |
| `libretro-fbneo` | `libretro/FBNeo` @ `20b552525a5f` | `fbneo_libretro.so` | arcade, fbneo, neogeo, cps1, cps2, cps3 | **FBNeo non-commercial** | `src/burner/libretro/Makefile USE_CYCLONE=0`. Very large build | 81.8 MiB |
| `libretro-mame2003-plus` | `libretro/mame2003-plus-libretro` @ `a4df20aee7e1` | `mame2003_plus_libretro.so` | mame | **MAME non-commercial** | `Makefile`. Very large build | 42.9 MiB |

PSP stick: `pocket-inputd` reports a circle, so a full diagonal push is 0.71 on both axes, which some PSP games take for walking. `retroarch_opt.c` turns PPSSPP's "Analog Circle vs Square Gate Compensation" on by default: a full push reaches 1.0 on both axes, straight directions stay as they are.

**Dreamcast (Flycast).** How it was made faster, with numbers: `docs/dreamcast-performance.md`. Menus run at 60 pictures/s; the heaviest fight known so far at 59 to 60 (45 before the second round, 2026-12-26; single seconds at 91 to 97 %). Naomi 2 games are refused by our build. Saves: a memory card per game in the saves folder (`reicast_per_content_vmus` = `VMU A1` is our default), named after the game's product number. `L2` / `R2` are the Dreamcast's triggers; the host passes them (and the stick clicks) to `psx` and `dreamcast` only, since some other cores use those ids for something else (`retroarch_input.c`). **Cheats (2026-12-27):** our patch `0002` connects `retro_cheat_set` to Flycast's own cheat engine; codes are taken over between two pictures on the emulator's thread. A code is `<op><bits>:<addr>:<value>[:<count>:<addv>:<adda>]` (hex, RAM offset; `S` set, `E` `N` `G` `L` only if equal, not equal, greater, less), several joined by `+`; without a `:` it is read as GameShark / CodeBreaker. A code that is wrong or outside the memory is left out. The list comes from libretro-database, turned into these codes by `scripts/pack-dreamcast-cheats.py` (272 games, 5,113 cheats). Addresses differ per region: only a list for the same region is taken automatically, others are offered. Network play options are hidden. Our patch `0001` holds the speed work (SH4 JIT, idle loops, drawing-list parsing and sound on other threads), gives the core a log function when the host has none (it crashed) and leaves the UI's `SIGPIPE` handler alone.

PPSSPP also needs data files (system fonts, per-game fixes, tables): `/usr/share/pocketos/cores/PPSSPP`. A full `PPSSPP` folder in `/mnt/SD1/bios` (with `compat.ini`) is used instead when it exists. PSP saves are folders in `/mnt/SD1/saves/PSP/SAVEDATA`. States made with 1.20.4 load in 2.0.2.

**PPSSPP speed:** what the 21 patches, the drawing path and the options do, with numbers, trade-offs and what did not help: `docs/psp-performance.md`. Auto frameskip and generated mipmaps are our defaults (`retroarch_opt.c`).

Patches are carried for PPSSPP (above) and FBNeo: `os/package/libretro-fbneo/0001-faster-z80-qsound-and-cps-tiles.patch` (20 % less time per CPS2 frame, same picture and sound; rebuild one core with `build-image.sh --dev=libretro-fbneo`, which writes `output/images/roms-partition/cores/`). Full commit hashes are in each `.mk`; each `.hash` holds the SHA-256 of the archive and of the licence files.

**CV1000 games (Cave: Espgaluda II, Mushihime-Sama, DeathSmiles, ...; 2026-12-27):** `0002-faster-cv1000-sh3-and-blitter.patch`. The SH-3 gets a fast path for its common instructions (`src/cpu/sh4/sh4fast.inc`), the blitter draws 16 pixels at a time on three threads, the picture cut in bands of 16 rows (`src/burn/devices/epic12_fast.inc`). Espgaluda II at 2 GHz, 1200 frames from a save state: 20.4 to 8.5 ms a frame, 880 to 6 frames over 16.7 ms; from power on (2600 frames) 26.1 to 8.6 ms. Every frame and all sound identical to the plain code; 150,000 random SH-3 programs too. To compare runs of these games hold the clock still (`time()`): the board has a clock chip and the game reads it. The other games of the board were not run.

**Nintendo 64 (2026-12-30).** Our defaults in `retroarch_opt.c`: drawn at 512 x 384 (patch 0012), look Soft. Speed on the handheld and our patches: "Nintendo 64 (Mupen64Plus-Next)" below.

**PICO-8 (2026-12-30).** Two ways to play, chosen automatically (`games_pico8.c`):
- FAKE-08 inside PocketOS, with the in-game menu. Our patch counts the Lua steps of a frame: `stat(1)` always said 50 %, so carts that work until the frame is used up never came back and the whole UI would have stood still. A cart that takes 10 s of PICO-8 time for one frame is stopped, and a failed cart is closed ("This game could not start") instead of showing FAKE-08's own menu. Patch 0005: `btnp()` repeats after the time PICO-8 takes (it counted every frame twice). Patch 0004: the sine table was one entry short (cos(0) read whatever came next in memory; right on the Mac by luck). The ARM core runs at full speed in the build container (`output/target/lib/ld-linux-aarch64.so.1 --library-path ...`): test there, a Mac build hides such bugs. Save states hold the whole game since patch 0003 (4 MB each; before, writing the Lua state failed silently). It opens the cart file itself (patch 0002): taken from memory it only kept our pointer, read it in the first frame after we had freed it, and on the handheld every cart ended at an empty `>`; reset had no name to load again either. The test host on the computer had kept the memory, so test a core with the buffer freed, on the handheld. Of 56 free carts from the Lexaloffle site 10 do not run: script errors, or they load further carts from the internet.
- The user's own PICO-8, when `pico8_64` and `pico8.dat` (the Raspberry Pi download; the BIOS page says so) are both in `bios`: a program of its own like a port (`pocket-port-run`, `kind=pico8`), so no in-game menu, save states or Switch game; `MENU` + `START` closes it, settings and saves are in `<SD1>/.pocketos/pico8`. Tried with a real 0.2.5g on the handheld (2026-12-30) and with a stand-in program (`scripts/test-port-run.sh`). A cart made with a newer PICO-8 is refused ("Future version") and leaves the user at its prompt.

A cart saved as a picture (160 x 205 PNG) is its own cover; any other PNG in the folder is ignored.

All 19 cores are enabled in `os/configs/common.config`. **After updating a core**, change its line in `frontend/src/domains/games/games_corever.c` too (the version shown in Emulation settings › Systems); `check-architecture.sh` fails until it matches.

## Licences

PocketOS itself is AGPL-3.0-only. Each core is a separate shared object loaded at run time and keeps its own licence (recorded in `<PKG>_LICENSE` / `_LICENSE_FILES`, so `make legal-info` collects it).

- **Free licences, OK to ship:** mGBA (MPL-2.0), Gambatte, Nestopia UE, Beetle PCE Fast / NeoPop / Cygne, PCSX ReARMed, PPSSPP, Stella 2014, ProSystem, Mupen64Plus-Next (GPL-2.0 / GPL-2.0+), Handy (Zlib), FAKE-08 (MIT).
- **Non-commercial (they forbid selling, or any commercial product or activity); shipped, see the decision below:**
  - `snes9x`: "freeware for PERSONAL USE only", commercial use needs the authors' permission (`LICENSE`).
  - `genesis_plus_gx`: "Redistributions may not be sold, nor may they be used in a commercial product or activity" (`LICENSE.txt`).
  - `picodrive`: same wording as Genesis Plus GX: "may not be sold, nor may they be used in a commercial product or activity" (`COPYING`).
  - `fbneo`: may not be sold, leased or rented, no donations "to support your work on any project that uses the FB Neo source code" (`src/license.txt`), plus the MAME licence.
  - `mame2003_plus`: classic MAME 0.78 non-commercial licence (`LICENSE.md`).

  **Decision (2026-12-06): ship all five and take donations.** That's what the large handheld firmware projects do: Knulli (Ko-fi tips, occasional alpha builds for supporters) and MustardOS/muOS (Ko-fi monthly tiers with testing builds and credits) both ship FBNeo and MAME. FBNeo's licence still says "You may not ask for donations to support your work on any project that uses the FB Neo source code", so this is an accepted risk, not a loophole. Keep the risk low by holding to the rules in the README's **Support PocketOS** section:
  - Every public release is free, and no feature is ever supporter-only. Supporter builds are unstable test builds that become free public releases.
  - Donations are described as paying for devices, SD cards and servers, never as payment for PocketOS or for any core.
  - Never sell images or bundle them with paid hardware.

  **If a core's authors object:** remove that core from the image and the OTA package (set it to `# ... is not set` in the defconfig) and offer it as a separate free download that PocketOS installs into `/mnt/SD1/cores`, so non-technical users still get it without a PC. Free replacements where they exist: `bsnes`/`mesen-s` for SNES, `blastem` (GPL-3.0) for Mega Drive. There is no free-licence replacement for FBNeo or MAME 2003-Plus at this size.

### Cheat database (libretro-database, CC BY-SA 4.0)

The in-game cheats menu (`docs/ux/cheats.md`) ships the `cht/` folder of [libretro-database](https://github.com/libretro/libretro-database) at commit `493bd57d76085920649f3e2e07fb14c766fc638b`, licensed **Creative Commons Attribution-ShareAlike 4.0 International**. Package `os/package/pocketos-cheats` fetches that commit once (shallow, sparse) into `$(DL_DIR)/pocketos-cheats/<commit>` and runs `scripts/pack-cheats.py`, which keeps only the systems with a shipped core (nes, fds, snes, gb, gbc, gba, megadrive, mastersystem, gamegear, segacd, pcengine, pcenginecd, psx, ngp, ngpc, wonderswan, wonderswancolor, atari2600, atari7800, atarilynx; ES-DE folder names) and stores each `.cht` **unchanged** as a zlib stream in `<sys>.pak`, indexed by title in `<sys>.idx` (~8.9 MB in total).

- Installed read-only to `/usr/share/pocketos/cheats/` together with the full licence text (`LICENSE`, copied from the repository at that commit) and `SOURCE` (repository URL, commit, licence, how the files were packed). That is the attribution and licence notice CC BY-SA 4.0 §3(a) asks for; keep both files next to the data in every image and OTA package.
- Packing is not an adaptation (the cheat files are byte-identical once inflated), so no ShareAlike obligations reach PocketOS code; the data stays CC BY-SA 4.0 and anyone may extract it.
- The UI says where a cheat comes from (`built-in` sub-label, help line `from the libretro cheat list.`).
- **PSP:** `psp.pak` / `psp.idx` in the same folder are not from libretro: CWCheat codes collected at `Saramagrean/CWCheat-Database-Plus-`, commit `c8578fc0097b25f8c0b47e86f3a88176d9a96240`, **no licence stated**. Shipped by decision of the user (2026-12-26); remove the PSP lines from the package if an author objects.
- **Sega Saturn (2027-01-01):** `saturn.pak` / `saturn.idx` from the same libretro folder, packed by `scripts/pack-saturn-cheats.py`, which leaves out what cannot work (master codes, codes with `????`) and mends two typing slips, so these files **are changed**; `SOURCE` says so. 172 games, 1401 cheats, 34 KB. The codes are places in memory and differ by region: `cheat_sat_id.c` reads the region from the disc, and only a list of that region is taken automatically.
- Arcade cores (fbneo, mame2003_plus) get no built-in list: they read their own cheat formats.
- Bumping the data: change `POCKETOS_CHEATS_VERSION`, `make pocketos-cheats-dirclean`, rebuild, and update the commit here and in `docs/ux/cheats.md`.

## BIOS files

PocketOS ships **no** BIOS files. The host gives cores `RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY = $POCKET_FILES_ROOT/bios`, which is **`/mnt/SD1/bios`** on the device (`S99pocketos-ui` exports `POCKET_FILES_ROOT=/mnt/SD1`; `S06pocket-growroms` creates the folder; if it is not writable the host falls back to `/tmp/pocketos/bios`). Put the files there, at the top level, with these exact (case-sensitive) names:

| System | Core | Files in `/mnt/SD1/bios` | Required? |
| :--- | :--- | :--- | :--- |
| Famicom Disk System | nestopia | `disksys.rom` | **Required** for `fds` |
| Sega CD / Mega CD | genesis_plus_gx | `bios_CD_U.bin`, `bios_CD_E.bin`, `bios_CD_J.bin` (one per region) | **Required** for `segacd` |
| Master System / Game Gear / Mega Drive boot ROMs | genesis_plus_gx | `bios_U.sms`, `bios_E.sms`, `bios_J.sms`, `bios.gg`, `bios_MD.bin` | Optional |
| PC Engine CD | beetle-pce-fast | `syscard3.pce` (also `syscard2.pce`, `syscard1.pce`, `gexpress.pce`) | **Required** for `pcenginecd` |
| PlayStation | pcsx_rearmed | `scph5501.bin` (US), `scph5500.bin` (JP), `scph5502.bin` (EU); `scph1001.bin`, `scph101.bin`, `scph7001.bin` also accepted | Optional (built-in HLE BIOS works for most games; a real BIOS is more compatible) |
| Dreamcast | flycast | `dc/dc_boot.bin` | Optional (built-in HLE BIOS; the real one adds the boot animation and the clock / language menu) |
| PICO-8 | the user's own program | `pico8_64` and `pico8.dat` | Optional (without them FAKE-08 plays the carts) |
| Atari Lynx | handy | `lynxboot.img` | **Required** for `atarilynx` |
| Atari 7800 | prosystem | `7800 BIOS (U).rom`, `7800 BIOS (E).rom` | Optional |
| Game Boy Advance | mgba | `gba_bios.bin` | Optional (HLE built in) |
| Game Boy / Color | gambatte | `gb_bios.bin`, `gbc_bios.bin` | Optional (boot logo only) |
| Neo Geo / arcade | fbneo | `neogeo.zip` (and e.g. `pgm.zip`, `decocass.zip`) in the **same ROM folder** as the game, or in `/mnt/SD1/bios/fbneo/` | **Required** for Neo Geo / BIOS-based boards |
| MAME 2003-Plus | mame2003_plus | BIOS zips (e.g. `neogeo.zip`) next to the games in `roms/mame/`; optional `samples/`, `artwork/`, `hiscore.dat` under `/mnt/SD1/bios/mame2003-plus/` | Required for BIOS-based boards |

No BIOS needed: PSP (ppsspp), SNES (snes9x; except BS-X `BS-X.bin`, Sufami Turbo `STBIOS.bin`), 32X (picodrive), Neo Geo Pocket, WonderSwan, Atari 2600.

**Missing-BIOS check** (`frontend/src/domains/games/games_bios.c`). The table above is in code with each file's size and MD5 (libretro core docs, cross-checked with libretro-database `dat/System.dat`; where they disagree, `bios_CD_U.bin` and `bios_MD.bin`, both MD5s are accepted; `neogeo.zip` is checked for existence only). A file is stat-ed and size-checked first; its MD5 is computed once per path + size + mtime and cached in `<prefs dir>/bios-md5.cache`. Checks run only when a system tab is opened, when Y > `bios files` is opened, and when a game is launched; never at boot or while scrolling. A missing required file shows a red `bios missing` next to the game count and a sheet at launch (`ok`, or `launch anyway` when the core has a built-in fallback); a file with the wrong MD5 shows `bios file doesn't match (may not work)` with `launch anyway`. Optional files never nag; their status is in the `bios files` sheet. Conditional rules: `nes` needs `disksys.rom` only for `.fds` files, `pcengine` needs `syscard3.pce` only for CD images.

## Multi-disc games

`frontend/src/domains/games/retroarch_disk.c`. The host answers `RETRO_ENVIRONMENT_GET_DISK_CONTROL_INTERFACE_VERSION` (57) with 1 and keeps the callbacks a core registers with `SET_DISK_CONTROL_EXT_INTERFACE` (58; PCSX ReARMed, Genesis Plus GX, Beetle PCE Fast) or the older `SET_DISK_CONTROL_INTERFACE` (13). Playlist layout and parsing: `docs/rom-layout.md` "Multi-disc games".

- **Pause drawer:** a `change disc` row after `music player`, shown only when the core registered an interface and reports more than one disc (`gp_row_on`). Value `disc 1 of 3`; Left / Right pick a disc (the value turns blue when it is not the one in the drive), the help line names it with the core's label (`a puts in disc 2: Final Fantasy VII (USA) (Disc 2).`), A swaps and resumes with a `disc 2 is in` toast. Picking the disc already in says `disc 1 is already in`; a refused swap says `could not change disc` (red).
- **Swap:** libretro order: open the tray (`set_eject_state(true)`, skipped when the core already reports it open), `set_image_index`, close the tray again (always, even after a refusal, so the game never sits on an open drive).
- **Last disc:** after a swap the host writes `<POCKET_FILES_ROOT>/saves/<system>/<rom>.ldci` (an older flat `saves/<rom>.ldci` is still read) (RetroArch's file name and JSON: `image_index`, `image_path`). The next launch hands it back through `set_initial_image` (ext interface only) between `retro_init` and `retro_load_game`, so the game, and its quick-resume auto state, come back on the disc they left (a state is only valid with the disc it was saved on). The core checks the path against its playlist and falls back to disc 1 if the playlist changed. Cores with only the old interface start on disc 1. Snapshot runs never write it unless `POCKETOS_SNAPSHOT_STATES=1`.
- **Manual slots** do not record the disc: loading a slot saved on another disc than the one in the drive behaves as in RetroArch (swap first).

## Battery saves

`sram_io()` in `retroarch.c`: `<POCKET_FILES_ROOT>/saves/<system>/<rom>.srm`, `<system>` being the ROM folder name as for states (user decision 2026-12-22: before, the same file name on two systems shared one save). Written when play pauses and on exit, only when changed, through a temp file. While a game has no file there, the older flat `saves/<rom>.srm` is loaded; it is never changed or deleted, so an older PocketOS version still finds it (without later progress). Files that cores write themselves (second PS1 memory card, FBNeo, Sega CD) stay directly in `saves/`, the directory cores are given.

## Save states

`frontend/src/domains/games/games_state.c` (files, worker thread) and `games_slots.c` (pause menu grid). RetroArch naming, so states stay usable in RetroArch with the same core version:

- `<POCKET_FILES_ROOT>/states/<system>/<rom>.state1` .. `.state5`: manual slots; `<rom>.state.auto`: auto slot, written when you quit from the pause menu (`settings > games & apps > carry on where you left off`, default on). The next launch asks "continue where you left off?" (A continue, B start fresh); the choice is not remembered.
- `<state file>.thumb`: 176x132 thumbnail, 16-byte header (`PSTH`, u16 width, u16 height, little-endian, 8 reserved bytes) + raw little-endian RGB565, box-filtered and letterboxed from the core frame (not a screen read-back). Read straight into an SDL texture, only for the visible slots.
- Older flat `states/<rom>.state<N>` files are still listed, loaded and deleted.
- The core serialises on the UI thread (a memcpy); writing (temp file, fsync, rename) and reading run on one worker thread, so a several-MB PS1 state never stalls the UI. The serialisation buffer is freed as soon as it is written. Snapshot runs never write states unless `POCKETOS_SNAPSHOT_STATES=1` (tests against a scratch `POCKET_FILES_ROOT`).

## Size and build time

The rootfs image is **320 MiB** ext4 (`BR2_TARGET_ROOTFS_EXT2_SIZE="320M"`, 288M until 1.0.5; the slots `p5`/`p6` are 1 GiB, see `docs/ota-architecture.md`). `output/target` is about 241 MiB with PPSSPP. The table was measured on 2026-12-05 (stripped with `--strip-unneeded`, as `target-finalize` does):

| | Size |
| :--- | ---: |
| Rootfs before cores (`output/target`) | ~62 MiB |
| 13 small/medium cores | 41.6 MiB |
| `fbneo_libretro.so` | 81.8 MiB |
| `mame2003_plus_libretro.so` | 42.9 MiB |
| **All 15 cores** | **166.2 MiB** |
| Rootfs with all cores | ~228 MiB |

**Since 2026-12-05 fbneo and mame2003_plus are on the ROMS partition, not the rootfs (see "How the cores fit in"), so the rootfs no longer carries those 125 MiB.** The numbers below are the old all-on-rootfs measurement.

A trial `mkfs.ext4 -d` of that tree with the defconfig's options (256M, `-O ^64bit`, 5 % reserved, 1 KiB blocks) **fits, with only ~11 MiB free** (less than the 5 % root reserve). Anything else added to the image (for example a Rust web daemon) can make `rootfs.ext2` fail with "No space left on device". Options:

1. Turn off `BR2_PACKAGE_LIBRETRO_FBNEO` (-82 MiB) and/or `BR2_PACKAGE_LIBRETRO_MAME2003_PLUS` (-43 MiB) and copy those `.so` files to `/mnt/SD1/cores` instead (the host searches it, last).
2. Grow the A/B slots (`BR2_TARGET_ROOTFS_EXT2_SIZE`, `os/board/tui-brick-pro/genimage.cfg`, `docs/ota-architecture.md`; a partition-layout change, so existing devices need a reflash).



Build time (16 threads, cold ccache, in `pocketos-builder-ctr`): each small core takes well under a minute to a few minutes; MAME 2003-Plus took 75 s and FBNeo 144 s on this 16-thread host. On a 4-8 thread machine expect roughly 5-15 minutes each for those two.

## Verification done (2026-12-05)

- All 15 packages built in `pocketos-builder-ctr` (`make libretro-<core>`), zero errors. Every `.so` is `ELF 64-bit LSB shared object, ARM aarch64` and exports `retro_init`, `retro_run`, `retro_load_game`, `retro_get_system_info` (`readelf --dyn-syms`).
- Each core was `dlopen`ed under `qemu-aarch64-static -L output/target` by a small test program that calls `retro_set_environment`, `retro_get_system_info`, `retro_init`, `retro_deinit`: all 15 load and report their name and version. No ROM was run, and nothing was tested on the device.
- PCSX ReARMed build log shows `new_dynarec/linkage_arm64.S` and `psx_gpu_arm64_neon` (ari64 dynarec + NEON GPU); PicoDrive shows `-DDRC_SH2` / `cpu/sh2/compiler.o`.
- Flags follow what ROCKNIX uses for these cores on AArch64 handhelds (facts only): pcsx_rearmed ari64, fbneo `USE_CYCLONE=0` (ROCKNIX's `HAVE_NEON=1` is an ARM32 option and is not used here), mgba via CMake with `LIBMGBA_ONLY` + `BUILD_LIBRETRO`.

## Known gaps (UI side, not changed here)

- **FBNeo states:** always answer `GET_AUDIO_VIDEO_ENABLE`. No answer means online play to it: smaller states without the CPS3 pictures. States up to 1.0.0 are of that kind; `retroarch_unserialize()` knows them by their size.
- **Zipped ROMs:** `games_archive.c` handles them. fbneo, mame2003_plus (and any `fbneo_`/`mame*`/`neogeo*` core) get the `.zip`/`.7z` untouched. For every other core a `.zip` is extracted before `retro_load_game`: the first member whose extension is in the core's `retro_system_info.valid_extensions` (any non-archive member if the core lists none) is written to `/tmp/pocketos/rom-cache/<hash>/` (override: `POCKETOS_ROM_CACHE`), using the member basename only (path traversal ignored). Limits: 256 MiB per member, 4096 central-directory entries scanned, no zip64, no encrypted entries, stored/deflate only, CRC and size verified against real output (lying headers are rejected). Extraction is synchronous (cartridge ROMs only; disc systems do not offer `.zip`). The temp file is deleted right after load for `need_fullpath = false` cores, else on `retroarch_stop` / exit; stale cache dirs from crashes are purged on the next extraction. `.srm`/`.state` files are named after the archive basename. `.7z` is only offered for systems whose core reads it itself (arcade/fbneo/neogeo); it was dropped from `gba`. Multi-file archives (cue+bin) are unsupported, so `segacd` no longer offers `.zip`.
- `games_systems.c` still has a comment saying no cores ship in the image.

**Nintendo 64 (Mupen64Plus-Next).** Patches in `os/package/libretro-mupen64plus-next/`: 0001 our two alternating pictures; 0002 finished shaders in `<SD1>/.pocketos/cache/n64` (written when the game is quit); 0003 vector code on 64 bit; 0004 the thread switch keeps d8 to d15; 0005 a clear depth buffer is not cleared again (Mario Tennis: 200 times a picture); 0006 a real blit instead of `glCopyImageSubData()`, which on the PowerVR GE8300 does not wait for the drawing before it (shadows with holes or missing), a macro name that compiled out `glClearBufferfv()` and `glProgramBinary()`, and deleted textures leave every unit; 0007 colours wrap without `mod()` (its compiler makes white out of a constant black); 0008 the same picture is not built twice; 0009 a new picture starts black; 0010 the buttons are read before each picture when the drawing has its own thread. Two things stay off on purpose: the answer of `glGetStringi()` (with it GLideN64 uses `GL_EXT_buffer_storage` and all flat pictures are missing) and the ARMv8 checksum (32 bit instead of 64 for pictures, no speed gained). Defaults in `retroarch_opt.c`: 320x240 (640x480 runs Mario Tennis at 3/4 speed: the GPU is the limit), drawing on its own CPU core, no copies of colour and depth back to the console's memory. Which C file is really compiled is in `Makefile.common`: several exist twice, and the one in `custom/` is used. 0011 light effects drawn directly (`DirectLight.cpp`): games draw each spark into a helper picture and mix it in with `screen + spark * (1 - screen)`, reading the screen back; one screen copy and two target changes per spark. The spark is held back and blended onto the screen by the GPU; whatever else needs the helper picture gets it drawn first. Mario Tennis fire shot: 31-45 % speed before, 83-101 % after (handheld, 2026-12-30). The build script does not track headers: after changing a `.h`, delete the `.o` files or the core crashes at the start. After 8 misses in a row it pauses for 30, 60 ... 480 formulas and tries again, a hit starts the count over. (At first it stayed off until the game was closed: the start of a match in Mario Tennis draws its light as two halves and used the misses up, so the fire tail lagged after a fresh start and not after loading a state. Test effects from a fresh start too.) 0012 offers 512x384, our standard: half the panel, so 2 x 2, for nearly the speed of 320x240 (640x480 loses a quarter). **A core option value that is not on the core's own list is ignored without a word**, also from `POCKETOS_CORE_OPTS`: check the size that is really used before you believe a measurement. The N64 look is Soft; this core's pictures are bottom-up, so it never draws straight into a page (`ra_hw_top_down()`), or the panel shows them upside down: the GPU turns the picture over into a page of the picture's own size and the display engine enlarges it (`g_small.turn`, `retroarch_direct.c`), a quarter of the pixels. 0013 rounds normally outside the game: a game sets the chip's rounding mode (Perfect Dark: toward zero) and it stayed on in GLideN64, where 512 / 320 became 1.5999999 and a colour buffer 511 wide; the depth buffer did not fit, so a picture was drawn without depth and rooms showed through walls. Walking the same way: a broken picture in 6 of 9 runs before, 0 of 10 after. 0014 gives all drawing that never throws a pixel away a shader without `discard`: with it the PowerVR draws everything hidden behind a wall too. Perfect Dark, turning around, three runs each: 53 turns of our loop a second before (lowest 36 to 44), 58 after (46 to 55; turns, not new pictures); Mario Tennis unchanged, 43,000 cut-out drawings checked, none wrong. **What limits Perfect Dark is the graphics chip:** at 384x288 the same turn never drops below 59. Tried and not used: `EnableInaccurateTextureCoordinates` (as fast as 0014, but far floors turn grainy), no LOD, standard filter, cheaper math for far textures (no gain). 0015 works out where a texture is read without divisions: clamp, mirror and wrap of an ordinary texture are whole numbers and powers of two, so one clamp, one `fract()` and one `min()` give the same positions as dozens of `mod()` a pixel (16.9 million positions compared, none different; pictures the game drew itself are scaled and keep the old way, `uTexPlain`). That arithmetic was the largest part of the chip's work, in every N64 game. Perfect Dark, lobby with the shining floor, turning around at 512x384, saved shaders, two runs each: 18.6 ms of the chip a picture before, 14.3 after. What is left there: about 6 ms without any texture work, 3 ms for the level of detail, 1.5 ms for four reads instead of one. Tried without gain: the second texture only where it is used, the table of levels from the processor. **Raise `m_formatVersion` in `glsl_ShaderStorage.h` whenever the shader text changes**, or the shaders kept on the card stay the old ones; they are built again at the next start of the game. How busy the chip is: `GPU Utilisation` in `/sys/kernel/debug/pvr/status` (mount debugfs), always at its top clock of 700 MHz. `scripts/bench-game.sh` with a stick held by a small program that finds the pad by its name (`PocketOS-Gamepad`; its event number changes when `pocket-inputd` starts again, and then nothing turns: look at pictures of the turn first); do not read `/dev/fb0` while measuring, that costs speed itself. The first time a place is seen its shaders are built: a hitch of up to 0.2 s, once per game and card. **"shown" in `[games]` and `bench-game.sh` counts turns of our loop, repeats included: a game that makes 30 pictures still says 60.** Count page flips that carry a new picture instead. 0016 Perfect Dark (U V1.1, by checksum): a frame that starts without a new reading of the controller makes the game set up the controller again and wait two pictures, and one such stop causes the next, so it stayed at 30 to 45 new pictures a second on any speed of processor. A frame now starts only when the reading is there, and the console's processor runs at twice the core's default speed (`CountPerOp` 1). 0017 links conditional branches between recompiled blocks on ARM64 (14 % of the emulation thread was looking them up), for every N64 game. New pictures a second, turning: slot 4 43 to 58.8, slot 3 46 to 59.0. What is left: the heaviest directions need nearly all of one processor core and 15.6 ms of the chip; a second waiting picture carries them (`docs/brick-pro-hardware.md`), 59.7 to 59.8 then. 0018 Perfect Dark and GoldenEye clip each room to the doorway it is seen through; at 512x384 the edges of that box fall between two pixels and were rounded to the nearest, so a room ended one pixel early and the sky stood beside it as a blue line. The box now grows to whole pixels and one more, never over the edge of the view. 0016 also runs the console's processor at eight times the default speed since 2026-12-31 (`CountPerOpDenomPot` 2 over `CountPerOp` 1): at twice, single pictures were late at the same heavy directions every time. 0019 keeps the last 1024 computed jumps in a small table (`jump_cache`) in front of the 1 MB one; every place that compiles, drops or replaces a block must call `JUMP_FORGET()`. 0020 passes drawing commands to the drawing thread without a lock and with fewer handle copies. **0021 fixes a crash that 1.0.4 has too:** one vertex more than there are was copied for each draw, read past the end of the list; when the list ends where the memory ends, the game is gone (exit code 139; 5 of about 200 runs of 25 s). Proof: a preloaded `malloc()` that puts every list of vertices (multiples of 88 bytes) right before a page nobody may read: old cores crash in the first seconds, with 0021 three Perfect Dark states, five games and Mario Tennis run. **Always look for "exit code" in the output of `bench-game.sh`**: its last line shows a good speed for a run that crashed. SDL puts its own crash handler in front (keyboard clean-up) and sends the signal again, so a handler that wants the true place must keep SDL from replacing it.

**Sega Saturn (YabaSanshiro, 2026-12-31).** Patches in `os/package/libretro-yabasanshiro/`: 0001 translated code kept numbers in registers a call may change (a black screen after "now loading"); 0002 the two CPUs wait for each other in loops, 90 % of all blocks run: those turns are counted, not run; 0003 the sound thread sleeps instead of spinning and may be 2/3 of a frame late; 0004 less drawing work for the same picture, and a steady rhythm: a game whose new pictures take longer than a vblank draws only those; 0005 a state saved while the disc was read crashed on loading; 0006 sound is given in `retro_run()`, and before the first frame a state is refused instead of "loaded" (going on where one left off started the game anew). Measured on the handheld in the real UI with one 3D game of the owner's (30 new pictures a second by itself), started from states in play: 75 s at 100 % speed, 30 pictures a second in play and 60 in light scenes, single seconds of 93 to 97 % where the scene changes, sound short only at the start; 89 MB for the whole UI, 65 C at the end. Before: 29 to 42 fps. It unloads. Pictures compared with the build before the speed work: 36, the same to the eye. Played on the handheld from power-on by a script through the real pad device (start, menus, aiming at enemies, shooting, game over): all of it works, 99 to 101 % in play. Its sound, recorded where the UI hands it out: no gap or click in 30 s of play, the same as from the unchanged core (two runs of that one differ as much). A quick save made in play goes on at the same spot after a restart of the UI; saving costs one second at 88 %. Cheats (0007, 2027-01-01): Action Replay codes, work memory only; every line of a code is used, a condition (`D`) guards the rest of its own code, `F` and `B` lines (the master code) are not needed. Open: other games, PAL, the sound by ear, a crash without a BIOS seen once by the owner (not reproduced), code that runs from video memory is translated anew each time (slow).

## A core must unload

Quitting a game calls `dlclose()`. If the library stays, so do its threads and memory (Flycast and PPSSPP did until 2026-12-26: the UI grew from 45 to 130 MB and more). Two causes, both fixed in the package's flags: "unique" symbols of C++ templates (`nm -D core.so | grep ' u '` must print nothing; `-fno-gnu-unique`), and exported C++ functions that `libstdc++`, which never unloads, binds to (`-Wl,--version-script` exporting only `retro_*`). Check a new core on the handheld: after quitting, `grep _libretro.so /proc/$(pidof pocketos-ui)/maps` must be empty.

## Building and checking one core

```bash
podman start pocketos-builder-ctr
podman exec -e BR2_DL_DIR=/workspace/build/dl -e BR2_CCACHE_DIR=/workspace/build/ccache pocketos-builder-ctr \
  make -C /workspace/build/buildroot-2024.02.9 O=/workspace/output libretro-gambatte
file output/target/usr/lib/libretro/gambatte_libretro.so   # ELF 64-bit ARM aarch64
output/host/bin/aarch64-buildroot-linux-gnu-readelf --dyn-syms -W output/target/usr/lib/libretro/gambatte_libretro.so | grep -E 'retro_(init|run)$'
```

`<pkg>-dirclean` then the same command rebuilds from scratch. To bump a core: change `<PKG>_VERSION`, download the new archive, and update the `.hash` (`sha256sum build/dl/<pkg>/<pkg>-<sha>.tar.gz`).

## Checked with free games on the handheld (2026-12-27)

Hidden runs from `/tmp` with homebrew and self-made files, picture looked at, the cores of 1.0.0:

| System | Core | Result |
| :--- | :--- | :--- |
| Game Gear, SG-1000 | Genesis Plus GX | runs |
| 32X | PicoDrive | runs |
| PC Engine | Beetle PCE Fast | runs |
| Neo Geo Pocket, Color | Beetle NeoPop | runs |
| WonderSwan, Color | Beetle Cygne | runs (one test program, both folders) |
| Atari 2600, 7800 | Stella 2014, ProSystem | runs |
| Atari Lynx | Handy | crashed at every start until 2026-12-27, runs now (free replacement boot rom) |
| Famicom Disk System | Nestopia UE | not tested: the core takes only the original BIOS |
| Sega CD, PC Engine CD | Genesis Plus GX, Beetle PCE Fast | not tested: need their BIOS |

Not covered by those runs: sound, buttons, and speed at the clock a real game gets (with the screen off the handheld stays at 408 MHz).

The Lynx crash: Handy asks for the log callback, ignores the answer "no" and calls whatever its own uninitialised struct holds. `games_code_env()` therefore writes `NULL` into it before it says no. Keep that for every core.
