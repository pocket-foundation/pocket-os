# PortMaster Integration Plan (TrimUI Brick Pro)

**Status:** Proposal (Dec 2026), with the P1 groundwork implemented (see [§10](#10-implemented-p1-groundwork)) and GPU-backed SDL working on the device (see [§11](#11-gpu-sdl2-and-first-device-run-2026-12-12)). Where this plan disagrees with the code, the code wins.
**Scope:** How to ship [PortMaster](https://portmaster.games) (the port manager GUI, plus its ports and runtimes) on PocketOS, and what PocketOS must add to do it.
**Markers:** **[verified]** means checked in a source file or binary listed in §9. **[verify on HW]** means it is likely but must be tested on a real Brick Pro. **[uncertain]** means there is conflicting or missing evidence.

---

## 1. Summary and recommendation

PortMaster is a set of bash scripts plus a Python 3 / PySDL2 GUI (`pugwash` + `harbourmaster`). It downloads ports and runtimes into a `ports` folder and runs each port as a plain `bash Port.sh`. PortMaster does not need much from a CFW: bash, Python 3 with TLS, SDL2, root access to `/dev/uinput` and `mount`, and a few files that let `device_info.txt` identify the device. **The hard part on PocketOS is the GPU, not PortMaster.**

Three facts decide the plan:

1. **PocketOS has no SDL2 video output that a separate process can use.** The target SDL2 2.28.5 is built with only `SDL_VIDEO_DRIVER_DUMMY` **[verified: `output/host/.../usr/include/SDL2/SDL_config.h`]**. `BR2_PACKAGE_SDL2_KMSDRM` and `BR2_PACKAGE_SDL2_OPENGLES` are in the defconfig, but Buildroot drops them silently because nothing provides `libgbm` or `libGLES` (`# BR2_PACKAGE_LIBDRM is not set`). `pocketos-ui` gets around this by drawing with the dummy driver and copying each frame to `/dev/fb0` itself (`frontend/src/main.c:111-182`). A port cannot do that, so today not even the PortMaster GUI can show a window.
2. **Almost every PortMaster port needs GLES.** That covers Godot/FRT, LÖVE, GameMaker (gmloader), FNA/Mono, gl4es and Box64 games, and also most "2D" SDL2 games, because SDL_Renderer chooses the GLES2 backend by default. A software-only stack would run the PortMaster GUI and only a small number of ports.
3. **A GE8300 GLES stack that matches our kernel already exists and is open to use.** Knulli ships `pvrsrvkm.ko` + `dc_sunxi.ko` (vermagic `4.9.191 SMP preempt mod_unload aarch64`, Imagination DDK `1.19@6345021`, "Dual MIT/GPL"). Our vendor kernel is also `4.9.191` with `CONFIG_PREEMPT=y` and no `MODVERSIONS` **[verified: ikconfig extracted from `output/images/kernel.bin`]**. The fbdev/glibc userspace blobs that match (DDK 1.19) are in `knulli-cfw/ge8300-drivers`. Knulli also has an SDL2 patch that adds a `mali` fbdev EGL video driver adapted for the GE8300.

**Recommendation (phased):**

| Phase | Goal | Gate |
| :--- | :--- | :--- |
| **P0 (spike, 1–2 days)** | Load Knulli's `pvrsrvkm.ko` on the PocketOS kernel, run `pvrsrvctl --start`, and render a GLES2 triangle with an SDL2 build that has the PVR `mali` driver. | Pass: GPU work moves into P1. Fail: use the P1-fallback (software fbdev SDL2 driver). |
| **P1 (minimal PortMaster)** | Add bash, Python 3 + OpenSSL, the GPU stack (if P0 passed), the PortMaster identity files, the supervisor "exit and relaunch" flow, a Ports shelf, and a PortMaster entry. PortMaster is downloaded on first use to the exFAT `ROMS` partition. | Acceptance tests in §6. |
| **P2 (GLES breadth)** | Get runtimes working: gl4es tuning, Godot/FRT, LÖVE, gmloader, Mono, Westonpack/Box64. Add zram or swap, pass ANALOG_STICKS correctly, add a compatibility badge. | Port matrix in §6. |
| **P3 (polish)** | Upstream a `pocketos` platform to PortMaster-GUI. Add suspend and volume handling during ports, port art, Recent Activity, and an optional armhf multilib. | — |

**Estimated rootfs size added (the 256 MiB slot currently uses about 65 MiB, `du output/target`):** about **+25 MiB** in P1 without the GPU, about **+32 MiB** with the GPU stack. PortMaster itself (about 46 MiB unpacked), its runtimes, and ports go on the exFAT `ROMS` partition, so they cost nothing on the slot and survive A/B OTA.

**Licensing:** The PortMaster GUI is MIT (`PortMaster-GUI/LICENSE`, © 2023-2025 Jacob). The release zip also bundles GPL-2.0 `gptokeyb2` and third-party tools (see its `licenses/` folder). Ports keep their own licences, and many need game data the user owns. **Recommendation: download `PortMaster.zip` on first use (24.6 MB, release `2026.11.17-0700`) and do not put it in git.** An optional build flag can bake a pinned zip into the rootfs for offline installs. The GE8300 userspace blobs are proprietary Allwinner/Imagination binaries that Knulli and muOS also redistribute. The `ge8300-drivers` repo has a GPL-2.0 LICENSE file, but that licence does not really cover the blobs. **[uncertain]** Treat them as "redistributed as other CFWs do" and record that in the package's `_LICENSE` line.

---

## 2. Requirements matrix

| # | What PortMaster needs | What PocketOS has today | Gap | How to fill it | Rootfs size |
| :-- | :--- | :--- | :--- | :--- | :--- |
| R1 | `bash` (all `*.txt` helpers and port scripts are bash; `control.txt` has a `#!/bin/bash` shebang) | BusyBox `ash` only (`output/target/bin/sh -> busybox`) | Missing | `BR2_PACKAGE_BASH=y` | ~1.3 MiB |
| R2 | Python ≥ 3.8 with `ctypes` (PySDL2), `ssl` (requests/HTTPS), `zlib`, `lzma` (tarfile), `bz2`, `xml`/expat, `hashlib`, `sqlite` not needed. The pure-Python deps are bundled in `pylibs/` + `exlibs/` (requests, certifi, PySDL2, loguru…) | None (only host-python) | Missing | `BR2_PACKAGE_PYTHON3=y`, `_PYC_ONLY`, `_SSL`, `_ZLIB`, `_XZ`, `_BZIP2`, `_PYEXPAT`; `BR2_PACKAGE_LIBFFI` comes in automatically | ~14–18 MiB |
| R3 | TLS for HTTPS downloads (GitHub releases, `portmaster.games` JSON) | `BR2_PACKAGE_LIBCURL_TLS_NONE=y` and no libssl. **This also means `pocket-update check/download` cannot use HTTPS today.** | Missing | `BR2_PACKAGE_OPENSSL=y` (libcurl then selects the OpenSSL backend automatically); `ca-certificates` is already enabled | ~4.5 MiB |
| R4 | SDL2 **with a video driver that can draw to `/dev/fb0`**, plus `SDL2_ttf` + `SDL2_image` for the GUI (`PYSDL2_DLL_PATH=/usr/lib`) | SDL2 2.28.5 with the **dummy driver only**; ttf/image/mixer present | **Blocker** | P1: patch SDL2 with the GE8300 `mali` fbdev EGL driver (§3.3). P1-fallback: a small software "fbdev" SDL2 video driver patch, or `BR2_PACKAGE_DIRECTFB` + `BR2_PACKAGE_SDL2_DIRECTFB` | 0 (rebuild) / DirectFB ~3 MiB |
| R5 | GLES2/3 + EGL (most ports) | None. The defconfig comment says glibc is "required for vendor PowerVR GE8300 userspace blobs", but no blob is installed | **Blocker for most ports** | New `os/package/powervr-ge8300/` (blobs from `knulli-cfw/ge8300-drivers` `fbdev/glibc`) + `pvrsrvkm.ko`/`dc_sunxi.ko` + `rgx.fw/sh.22.102.54.38` (§3.2) | ~5.5 MiB libs + ~1.5 MiB stripped `.ko` |
| R6 | `/dev/uinput` for gptokeyb/gptokeyb2 | `CONFIG_INPUT_UINPUT=y`; `pocket-inputd` already creates `PocketOS-Gamepad` | OK | — | 0 |
| R7 | An SDL GameController mapping for the pad, so that gptokeyb and ports see buttons | No mapping is shipped; the pad is `BUS_VIRTUAL` 0x504F/0x0003 v1 (`daemons/pocket-inputd/uinput_pad.c:41-47`) | Missing | A `gamecontrollerdb` line (§5.2), injected by `mod_PocketOS.txt` | <1 KiB |
| R8 | `mount -o loop` of squashfs runtimes (`$controlfolder/libs/*.squashfs`, xz/zstd) | Kernel: `CONFIG_SQUASHFS=y` with ZLIB/LZ4/LZO/**XZ/ZSTD**, `CONFIG_BLK_DEV_LOOP=y`, `OVERLAY_FS=y`, `FUSE_FS=y`. BusyBox has `FEATURE_MOUNT_LOOP`/`LOSETUP` **[verified]** | OK. **`docs/ota-architecture.md` is wrong when it says the kernel "supports ext4 + exfat (not squashfs/zstd)"** | Optionally `BR2_PACKAGE_UTIL_LINUX_MOUNT`/`_LOSETUP` for more reliable auto-loop | ~0.5 MiB |
| R9 | `pgrep`/`pkill` (`funcs.txt: pm_gptokeyb_finish` → `pkill -9 -f gptokeyb`), `ps`, `pidof`, `od`, `tr`, `find -iname`, `strings` | BusyBox has `od`, `find`, `strings`, `unzip`, `tar`; **no `pgrep`/`pkill`** | Partial | `BR2_PACKAGE_PROCPS_NG=y`, or a BusyBox config fragment that enables PGREP/PKILL | ~0.3 MiB |
| R10 | 7z, xdelta3, innoextract, astcenc, gptokeyb(2), libinterpose | Bundled inside PortMaster (`7zzs.aarch64`, `xdelta3`, …; glibc ≥ 2.29 needed) | OK (glibc 2.38) | — | 0 |
| R11 | CFW identity, so that `device_info.txt` works: `/etc/os-release` NAME, a device-name file (`/etc/board` is one of the probed paths), a display mode from `/sys/class/graphics/fb0/modes`, and the CPU from DT `compatible` (`sun50iw10` → `a133plus`) | `/etc/os-release` says `NAME=Buildroot`; `/etc/pocketos/board` (not a path PortMaster probes) | Missing | Overlay `/usr/lib/os-release` (`NAME=PocketOS`) + `/etc/board` (§3.4) | <1 KiB |
| R12 | Persistent `$HOME`/`XDG_*` for port saves | `HOME=/root` on the A/B rootfs (`S99pocketos-ui`), so saves are lost on OTA and differ per slot | Gap | The port runner exports `HOME`/`XDG_DATA_HOME`/`XDG_CONFIG_HOME` on `ROMS` (§3.5) | 0 |
| R13 | Free ALSA device + fb0 while a port runs | `pocket-musicd` keeps its miniaudio engine (and so the PCM device) open even when paused (`audio_engine.c: audio_pause → ma_sound_stop`). `pocketos-ui` holds SDL audio and the fb0 mmap | Gap | The supervisor handoff (§4.2) + a new musicd `release`/`acquire` command | 0 |
| R14 | RAM headroom (1 GiB device; Godot/Mono ports are heavy) | `CONFIG_SWAP=y`, **no `CONFIG_ZRAM`** | P2 | A swapfile on an ext4 loop image, or a swap partition. **[verify on HW]** Swap directly on exFAT is probably not possible | 0 |
| R15 | armhf ports (32-bit) | `CONFIG_COMPAT=y`, but no armhf libc | Optional | P3: armhf glibc multilib in `/usr/lib32` (muOS says TrimUI devices "do NOT support any armhf ports") | ~10–20 MiB |
| R16 | A RetroArch binary (a few ports call `$raloc/retroarch`) | Libretro runs in-process (`frontend/src/domains/games/retroarch.c`); there is no `retroarch` executable | Won't fix in P1 | List as incompatible | — |

---

## 3. Buildroot and rootfs changes

### 3.1 Defconfig additions (`os/configs/common.config`)

```make
# --- PortMaster P1 ---
BR2_PACKAGE_BASH=y
BR2_PACKAGE_OPENSSL=y
BR2_PACKAGE_PYTHON3=y
BR2_PACKAGE_PYTHON3_PYC_ONLY=y
BR2_PACKAGE_PYTHON3_SSL=y
BR2_PACKAGE_PYTHON3_ZLIB=y
BR2_PACKAGE_PYTHON3_XZ=y
BR2_PACKAGE_PYTHON3_BZIP2=y
BR2_PACKAGE_PYTHON3_PYEXPAT=y
BR2_PACKAGE_PROCPS_NG=y
BR2_PACKAGE_UTIL_LINUX_MOUNT=y        # optional: more reliable auto-loop squashfs mounts
BR2_PACKAGE_UTIL_LINUX_LOSETUP=y
# --- GPU (after the P0 spike passes) ---
BR2_PACKAGE_POWERVR_GE8300=y          # new BR2_EXTERNAL package, selects HAS_LIBEGL/HAS_LIBGLES
BR2_PACKAGE_SDL2_OPENGLES=y           # becomes effective once HAS_LIBGLES exists
BR2_GLOBAL_PATCH_DIR="$(BR2_EXTERNAL_POCKETOS_PATH)/patches"
# Remove the dead option: BR2_PACKAGE_SDL2_KMSDRM (no libgbm/DRM display on the vendor 4.9 kernel)
```

Check the option names against `build/buildroot-2024.02.9/package/python3/Config.in` (verified: `BR2_PACKAGE_PYTHON3_PYC_ONLY`, `BR2_PACKAGE_UTIL_LINUX_MOUNT`, `_LOSETUP` exist in 2024.02.9). Run `./scripts/build-image.sh --reconfigure` after editing.

### 3.2 New package `os/package/powervr-ge8300/` (P0/P1)

This is based on Knulli's `package/batocera/gpu/powervr-ge8300-driver/` (commit `ab3a680`).

- `Config.in`: `depends on BR2_aarch64 && BR2_TOOLCHAIN_USES_GLIBC`; `select BR2_PACKAGE_HAS_LIBEGL`, `select BR2_PACKAGE_HAS_LIBGLES`; `BR2_PACKAGE_PROVIDES_LIBEGL/LIBGLES = "powervr-ge8300"`. Leave out OpenCL and Vulkan.
- `powervr-ge8300.mk`: `SITE = https://github.com/knulli-cfw/ge8300-drivers.git`, **pin** `VERSION = 3213ecb88a9e9c6813a7a6aafe78da1f055aa050` (Knulli tracks `main`; we should not). Install to staging: Khronos headers + `egl.pc`/`glesv2.pc`. Install to the target **only**: `libEGL.so libGLESv2.so libGLES_CM.so libIMGegl.so libsrv_um.so libusc.so libglslcompiler.so libpvrNULL_WSEGL.so` (~5.5 MiB), `bin/pvrsrvctl`, `firmware/rgx.{fw,sh}.22.102.54.38` → `/lib/firmware/`. **Skip `libufwriter.so` (36 MiB), `libPVROCL`, `libVK_IMG`, `ocl_unit_test`.** Also create the `libGLESv2.so.2`/`libEGL.so.1` SONAME links that ports expect.
- Kernel modules: copy `pvrsrvkm.ko` and `dc_sunxi.ko` from Knulli's `board/batocera/allwinner/a133/fsoverlay/lib/modules/4.9.191/` into the package (or into `os/board/tui-brick-pro/modules/`). Run **`aarch64-…-strip --strip-debug`**, which takes `pvrsrvkm.ko` from 23 MiB to about 1–2 MiB. Install to `/lib/modules/4.9.191/`.
- Init script `os/board/common/rootfs-overlay/etc/init.d/S08pocket-gpu`: `insmod dc_sunxi.ko; insmod pvrsrvkm.ko; cd /lib/modules/4.9.191 && pvrsrvctl --start` (Knulli runs `pvrsrvctl --start` from its `rcS`). If it fails, log to `/boot/pocketos-boot.log`, do not abort the boot, and write `/run/pocketos/gpu=0` so the UI can show "software ports only".
- Version match: userspace DDK 1.19 (`aw_version`: "img-rgx: add 1.19 ddk", Allwinner commit `053c8c18`) matches module `Rogue_DDK_Linux rogueddk 1.19@6345021`. A mismatch shows up as `PVRSRV_ERROR_DDK_VERSION_MISMATCH`. **[verify on HW]** Knulli built the module for its own kernel build. Our `kernel.bin` comes from the MustardOS package (`reference/mustardos/internal/device/tui-brick-pro/package/`). Their vermagic is identical, but struct layouts could still differ. That is the purpose of the P0 spike.

### 3.3 SDL2 patch (`os/patches/sdl2/0001-add-pvr-ge8300-mali-fbdev-driver.patch`)

- Source: Knulli `board/batocera/allwinner/a133/trimui-brick/patches/sdl2/001-add-pvr-ge8300-mali-driver.patch` (1184 lines). It adds `src/video/mali-fbdev/`, `SDL_VIDEO_DRIVER_MALI` (driver name `"mali"`), opens `/dev/fb0` with `FBIOGET_VSCREENINFO`, and calls `SDL_EGL_CreateSurface` on a native fbdev window. Upstream SDL2 (`release-2.30.x` and `SDL2`) has **no** fbdev/mali backend **[verified via GitHub API]**, so we must carry this patch.
- **[uncertain]** The patch hunks against `configure`/`CMakeLists.txt` may need rebasing onto Buildroot's SDL2 **2.28.5**. Also make the patch enable `--enable-video-mali` by default when EGL is found, or add `SDL2_CONF_OPTS += --enable-video-mali` through a tiny `sdl2` hook in `os/external.mk`.
- `pocketos-ui` is unaffected: it sets `SDL_HINT_VIDEODRIVER=dummy` explicitly (`frontend/src/main.c:186`). Also pin `SDL_HINT_RENDER_DRIVER=software` there so the UI never picks up GLES by accident.
- **P1-fallback (only if P0 fails):** write a ~300-line software `fbdev` SDL2 video driver (`CreateWindowFramebuffer` → mmap `/dev/fb0`, the same approach as `main.c:fbdev_open`), or enable DirectFB. That is enough for the PortMaster GUI and SDL software-renderer ports only.

### 3.4 Rootfs overlay files (`os/board/common/rootfs-overlay/`)

| File | Content / purpose |
| :--- | :--- |
| `usr/lib/os-release` (+ `etc/os-release` symlink) | `NAME=PocketOS`, `ID=pocketos`, `VERSION_ID=<from /etc/pocketos/version>`. `device_info.txt` then sets `CFW_NAME=PocketOS`, and harbourmaster uses `HM_PLATFORMS['default']` (`PlatformBase`). **[verify]** that the overlay overrides the file Buildroot generates (overlays are copied after `os-release` is written in `target-finalize`). |
| `etc/board` | `TrimUI Brick Pro`. This is probed by `device_info.txt` (`for dfile in … "/etc/board"`). It also matches `*brick*` in `detect_dynamic_rumble`. |
| `roms/` (empty dir) | Mount point. `S06pocket-growroms` adds `mount --bind /mnt/SD1/roms /roms` after mounting p7. PortMaster's default paths are then used without changes: `controlfolder=/roms/ports/PortMaster` (fallback branch of `control.txt`), and `tools_dir=ports_dir=scripts_dir=/roms/ports` (`harbourmaster/config.py:detect_paths()` else-branch). |
| `usr/share/pocketos/portmaster/mod_PocketOS.txt` | The CFW "mod" file that ports source after `control.txt` (`[ -f "${controlfolder}/mod_${CFW_NAME}.txt" ] && source …`). It sets `CUR_TTY=/dev/null` (no fbcon: `CONFIG_FRAMEBUFFER_CONSOLE` is unset), `GODOT_OPTS="--resolution 1024x768 -f"`, `GODOT2_OPTS`, `ANALOG_STICKS=2` (see §5.3), appends the PocketOS pad mapping to `/tmp/gamecontrollerdb.txt`, re-exports `sdl_controllerconfig`, and defines `pm_platform_helper` to write `/run/pocketos/port.name`. The runner copies it into `$controlfolder` before every launch, because PortMaster self-updates can replace that folder. |
| `usr/share/pocketos/portmaster/gamecontrollerdb.pocketos.txt` | The pad mapping lines (§5.2). |
| `usr/libexec/pocketos/pocket-port-run` | The bash runner described in §4.2 (environment, logging, process group, cleanup). |
| `usr/libexec/pocketos/pocket-portmaster-install` | First-run installer: `curl -L` `PortMaster.zip` + `.md5` from `github.com/PortsMaster/PortMaster-GUI/releases/latest/download/`, verify the MD5, `unzip` into `/roms/ports/`, then run `device_info.txt -f`. It also takes an offline zip dropped in `/mnt/SD1/updates/PortMaster.zip`. |

### 3.5 Partition placement, A/B OTA, and exFAT

- **PortMaster, runtimes and ports go on `ROMS` (p7, exFAT)** at `/mnt/SD1/roms/ports` (seen as `/roms/ports`). An OTA only rewrites p5/p6 (`pocket-update apply`), so ports and PortMaster updates survive a slot flip. Only the rootfs pieces (bash, python, GPU, overlay files) follow the slot, and both slots carry the same versions after an update. `scripts/build-image.sh` builds the p7 seed image `roms.vfat` from `output/images/roms-partition/`, and `S06pocket-growroms` reformats p7 on first boot but keeps `/cores` (it stashes `cores/*.so` in RAM across the reformat). Anything else in the seed image, including a baked-in PortMaster, is lost on first boot. PocketOS therefore ships no PortMaster files there; PortMaster is downloaded on first use (or taken from `SD1/updates/PortMaster.zip`).
- **Port `$HOME`:** the runner exports `HOME=/mnt/SD1/.pocketos/home`, `XDG_DATA_HOME=$HOME/.local/share`, `XDG_CONFIG_HOME=$HOME/.config`. This keeps saves off the A/B rootfs. Do not use this `HOME` for `pocketos-ui` itself.
- **exFAT permissions:** p7 is mounted with `umask=000`, so every file is effectively `0777`. Scripts and binaries can execute without `chmod`. PortMaster expects this: `hm_install._fix_permissions` returns early unless the filesystem is `ext4/ext3/overlay`. Its `chmod -R +x .` in `pm_launch.txt` only prints harmless errors. **[verify on HW]** whether the vendor `exfat` driver returns `EPERM` on chmod. If ports trip over it, consider the `quiet` mount option if the driver supports it.
- **No symlinks on exFAT:** PortMaster ports are packaged without symlinks because muOS, spruce and TrimUI all keep ports on FAT/exFAT. Shared libs inside ports use real files. Runtimes are squashfs images, and **symlinks inside a mounted squashfs work** (the mountpoint dir sits on exFAT, the contents do not). A port that really needs symlinks can run from an ext4 loop image (`/mnt/SD1/.pocketos/ports-ext4.img`), but that is only a fallback and is not planned.
- **Case-insensitive names:** this does not matter for PortMaster (TrimUI and muOS are the same).

---

## 4. Frontend integration

### 4.1 UI surfaces (domain `frontend/src/domains/games/`)

- **Ports shelf**: a new pseudo-system in Games that sits beside the 8 libretro consoles (`games_library.h: GAMES_CON_COUNT 8`). Ports have no `core_so`, so do not force them into `game_console_t`. Add `games_ports.c/.h` (≤ 400 lines each, added to `SRCS` in `frontend/Makefile`):
  - Scan `/roms/ports/*/port.json` and `*/*.port.json` (the same globs as `harbourmaster/hm_ports.py:181`). Read `attr.title`, `attr.desc`, `attr.porter`, `attr.reqs`, `attr.runtime`, `attr.image.screenshot`, and the script name from `items`.
  - Cards use the screenshot art in landscape 4:3 (these are game screenshots, not 2:3 book covers). Metadata text is ≥ 16 px. Clip text with `font_draw_ellipsis()`. The breadcrumb is `Games › Ports`.
  - Hints via `shell_draw_hints()`: `A` Launch, `B` Back, `Y` Options (Details / Uninstall via PortMaster), `X` Open PortMaster.
  - Badge `Needs GPU` when `/run/pocketos/gpu=0` and `reqs`/runtime implies GLES (Godot/FRT, LÖVE, gmloader, Mono, gl4es).
  - Empty state (see `docs/empty-states.md` conventions): "No ports yet. Open PortMaster to download free and open-source games (Wi-Fi needed)." with a focusable `Open PortMaster` button.
- **PortMaster app entry**: the first tile of the shelf and an Apps/Home entry. If `/roms/ports/PortMaster/PortMaster.sh` is missing, show an install sheet: "Download PortMaster (25 MB)?", progress from `/run/pocketos/portmaster-install`, `B` cancels.
- **Recent Activity**: record port launches in `core/recents` as **Recent** only. Never record them as **Continue**, because PocketOS cannot save state for a native port (§13.5 keeps Continue and Recent distinct).

### 4.2 Launch flow: "exit and relaunch" through the supervisor

Recommended over fork/exec-and-wait. The port then gets the whole 1 GiB of RAM, fb0, ALSA and input without any interference, and the restart loop already exists in `S99pocketos-ui`.

1. **The UI prepares** (new core helper, e.g. `core/launcher.c`, so other domains can reuse it):
   - `media_stop_active()` (`domains/media/media_session.h:132`) stops music or video under the Unified Media Session rule. Then send the new `release` command to `pocket-musicd`, which runs `ma_engine_uninit`/`ma_device_uninit` so the PCM device is closed.
   - Write `/run/pocketos/resume` (screen route + cursor + shelf index) and record the Recent entry.
   - Atomically write `/run/pocketos/launch` (`kind=port`, `script=/roms/ports/Foo.sh`).
   - `SDL_Quit()`, `fbdev_close()`, then `exit(86)` (a reserved "handoff" code).
2. **The supervisor** (`S99pocketos-ui` loop, modified): after `pocketos-ui` exits, if `/run/pocketos/launch` exists, run `/usr/libexec/pocketos/pocket-port-run`, delete the file, and restart the UI with `POCKET_RESUME=1`.
3. **`pocket-port-run`** (bash):
   - Exports `HOME`/`XDG_*` (§3.5), `PATH`, `PYSDL2_DLL_PATH=/usr/lib`, `HOTKEY=guide`, `SDL_VIDEODRIVER=mali` (P1) and `TERM=linux`.
   - Copies `mod_PocketOS.txt` into `$controlfolder`. If the cached `device_info_pocketos_trimui_brick_pro.env` is missing or stale, regenerates it (§5.3).
   - Saves the fb0 mode with `fbset -s` or `FBIOGET_VSCREENINFO` (via a tiny helper).
   - Runs `setsid bash "$script"`, writing the PGID to `/run/pocketos/port.pgid` and output to `/mnt/SD1/.pocketos/logs/ports/<name>.log`. Keep the last 5 logs.
   - Cleanup on return: `pkill -9 -f gptokeyb`; kill any process still in the PGID; `umount -l` every mount under `/roms/ports` (runtimes left behind by a killed port); restore the fb0 mode and **pan back to `yoffset=0`**; restore the amixer levels; send `acquire` to `pocket-musicd`; delete `port.pgid`.
4. **The UI resumes**: when it sees `POCKET_RESUME`, it restores the route and cursor from `/run/pocketos/resume`.
   - It must re-query `FBIOGET_VSCREENINFO` and pan to page 0 on start. An EGL port that double-buffered the screen can leave `yoffset=768`. The UI would then blit into the hidden page and the screen would look frozen.
   - If the port's exit code ≠ 0 within 3 s, show a toast with the log path ("Port exited (code N) — log saved to SD1/.pocketos/logs/ports").

**PortMaster GUI** runs through the same runner with `script=/roms/ports/PortMaster/PortMaster.sh`. Its `pm_hook_frontend_refresh` is a no-op for us, because the Ports shelf rescans the folder on resume.

### 4.3 Input while a port runs

- `pocket-inputd` keeps running. Its single `PocketOS-Gamepad` uinput device is the only pad (the GPIO keys are polled directly, so no duplicate raw device exists).
- gptokeyb/gptokeyb2 (bundled with PortMaster, run by the port scripts as `$GPTOKEYB "bin" -c x.gptk &`) read the pad through SDL GameController. They therefore **need the mapping from §5.2** and add a virtual keyboard/mouse through `/dev/uinput` (`CONFIG_INPUT_UINPUT=y`). With `gptokeyb2`, `libinterpose.aarch64.so` (LD_PRELOAD) hides the raw pad from the port.
- **Exit hotkey (defense in depth):**
  - gptokeyb kill combo `HOTKEY + START`. With `HOTKEY=guide` that is **MENU + START**. The default without `HOTKEY` is SELECT + START.
  - Not every port uses gptokeyb, so **`pocket-inputd` also gets a watchdog**: while `/run/pocketos/port.pgid` exists, holding **MENU for 2 s** sends `SIGTERM` to the process group, then `SIGKILL` after 3 s (about 30 lines of C; keep the daemon's `sigaction`/`poll()` rules from AGENTS.md).
- **Volume keys:** the UI normally handles `KEY_VOLUMEUP/DOWN`. While a port runs, `pocket-inputd` must step `amixer 'digital volume'` itself, because there is no OSD. **Brightness/FN** is P3.

### 4.4 Overlay and in-game menu limitations

The PocketOS in-game overlay (`game_overlay_screen.c`, `games_pause.c`, save states, 3-channel mixer §6.7.1) only works with the in-process libretro host. **It is not available for ports**: there is no compositor, and each port owns fb0. Ports keep their own menus. Document this in the UX spec: "Ports: no PocketOS overlay; MENU+START or hold MENU 2 s to quit; saves are the game's own." The Music session-only mixer channel does not apply, because music is stopped before launch.

---

## 5. Brick Pro device configuration

### 5.1 Display

- 1024×768, 4:3, 60 Hz, orientation 0, `/dev/fb0`. `device_info.txt` reads `/sys/class/graphics/fb0/modes`. The resulting caps include `1024x768 4:3 hires analog_* rumble power 1gb aarch64` (the `ultra` cap needs ≥ 4 GB and is excluded for A133 anyway).
- Godot: `--resolution 1024x768 -f`. Many ports use their own 640×480 or 4:3 assets, which scale exactly to 1024×768 by ×1.6 (no letterboxing).

### 5.2 Buttons: SDL mapping for `PocketOS-Gamepad`

SDL's Linux joystick backend numbers buttons by key code, starting at `BTN_JOYSTICK`, then the codes below it. For our key list (`daemons/pocket-inputd/main.c:21-29`) that gives:

`b0 SOUTH(B)`, `b1 EAST(A)`, `b2 NORTH(X)`, `b3 WEST(Y)`, `b4 L1`, `b5 R1`, `b6 L2`, `b7 R2`, `b8 SELECT`, `b9 START`, `b10 MENU`, `b11 L3`, `b12 R3`, `b13 F1`, `b14 F2`, `b15 VOL−`, `b16 VOL+`, `b17 HOME`.

Axes are `a0 LX`, `a1 LY`, `a2 RX`, `a3 RY`, and the D-pad is `h0`. **[verify on HW]** with SDL `testcontroller`/`controllermap` and `evtest`.

GUID (bus `0x0006` virtual, vendor `0x504F`, product `0x0003`, version `1`; CRC field left 0 so it matches any name CRC): `060000004f5000000300000001000000`.

Positional mapping (now the optional **A bottom** layout; the default is label-matched, see §12.2):

```
060000004f5000000300000001000000,PocketOS-Gamepad,a:b0,b:b1,x:b3,y:b2,back:b8,start:b9,guide:b10,leftshoulder:b4,rightshoulder:b5,lefttrigger:b6,righttrigger:b7,leftstick:b11,rightstick:b12,dpup:h0.1,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,leftx:a0,lefty:a1,rightx:a2,righty:a3,platform:Linux,
```

Note the Linux quirk: `BTN_NORTH == BTN_X (0x133)` and `BTN_WEST == BTN_Y (0x134)`, so SDL `x` (west) is `b3`. Add a **Settings → Games → Ports → "Confirm button: B (bottom) / A (right)"** toggle that writes the label-matched variant (`a:b1,b:b0,x:b2,y:b3`). muOS ships both variants for the Brick (`reference/mustardos/internal/device/tui-brick-pro/control/gamecontrollerdb/{modern,retro}.txt`).

### 5.3 Analog sticks

Both Hall-effect sticks come out of `pocket-inputd` as `ABS_X/Y/RX/RY` (±32767, inverted in the daemon).

**Known detection problem:** `device_info.txt:detect_dynamic_controls()` ignores `/devices/virtual/*` input devices on DT systems and only trusts DT joypad nodes or daemons that hold `ttyS`/`adc` fds. It will therefore report `ANALOG_STICKS=0` for our uinput pad, and I²C is not on its list.

- P1 workaround: after `device_info.txt -f`, patch the cached `device_info_pocketos_trimui_brick_pro.env` with `ANALOG_STICKS=2` and add `analog_1 analog_2` to `DEVICE_CAPABILITIES`. Also set `ANALOG_STICKS=2` in `mod_PocketOS.txt`.
- P3: upstream a PocketOS identity hook. Spruce already has `/tmp/spruce_device_info.env`, so a generic `/run/cfw_device_info.env` is a reasonable thing to ask for.

### 5.4 Hotkeys and rumble

- Exit a port: **MENU+START** (gptokeyb, `HOTKEY=guide`), or hold MENU 2 s where that is switched on (§13.1).
- Rumble: GPIO 227 (`/sys/class/gpio/gpio227/value`). Ports drive rumble through SDL haptics, which our uinput pad does not expose (no `EV_FF`), so there is **no rumble in ports in P1**. Adding `EV_FF` to `pocket-inputd` is P3.

---

## 6. Phased implementation and acceptance tests (on device)

### P0: GPU spike (go/no-go)

Steps:

1. Copy the stripped `pvrsrvkm.ko`/`dc_sunxi.ko`, the blobs and the firmware to an SD build by hand.
2. Run `insmod` and `pvrsrvctl --start`.
3. Build SDL2 2.28.5 with the patched `mali` driver and run `testgles2`.

Acceptance:

- `dmesg` shows PVR init without a `DDK_VERSION_MISMATCH`.
- `/sys/module/pvrsrvkm` exists.
- `SDL_VIDEODRIVER=mali testgles2` draws on the panel at 1024×768 for 60 s.
- Leaving `testgles2` and starting `pocketos-ui` gives a correct UI (pan reset works).

### P1: Minimal working PortMaster

Steps:

1. Make the defconfig changes in §3.1, add the `powervr-ge8300` package, the SDL2 patch, the overlay files from §3.4, and the `/roms` bind mount.
2. Add the musicd `release`/`acquire` commands and the inputd watchdog plus volume handling.
3. Add the supervisor handoff and `pocket-port-run`.
4. Add the Ports shelf, the PortMaster tile and the installer sheet.
5. `./scripts/check-architecture.sh` passes.

Acceptance:

1. On a fresh flash with Wi-Fi up: Games → Ports shows the empty state. `Open PortMaster` asks to download, installs to `SD1/roms/ports/PortMaster`, and the PortMaster GUI then opens fullscreen and can be driven with the D-pad, A and B.
2. `bash /roms/ports/PortMaster/device_info.txt` prints `CFW_NAME PocketOS`, `DEVICE_NAME TrimUI Brick Pro`, `DEVICE_CPU a133plus`, `GPU_DRIVER powervr`, `DISPLAY 1024x768 (4:3)`, `CFW_GLIBC 238`, and (after the patch) `ANALOG_STICKS 2`.
3. A port that only needs SDL2 and gptokeyb installs from the GUI, appears on the Ports shelf after return, launches, takes input, plays sound, and quits with MENU+START. The UI comes back to the same shelf position within 3 s.
4. A Godot/FRT port (runtime squashfs download + loop mount) runs. After quitting, `grep /roms/ports /proc/mounts` is empty.
5. Music playing before launch is stopped. After return, musicd still works (play a track) and nothing auto-resumes.
6. Holding MENU 2 s inside a port that does not use gptokeyb returns to the UI.
7. Volume keys change the level while a port runs.
8. An OTA to the other slot keeps all ports and PortMaster, and they still launch.
9. Unplugging power mid-install leaves a state the installer can recover from on the next try (MD5 check, unzip into a temp dir, then rename).

### P2: GLES breadth and robustness

Steps:

- Test and fix a port matrix: one each of Godot 3/4 (FRT), LÖVE 11.5, gmloader (GameMaker), FNA/Mono, gl4es (`LIBGL_FB` value on PVR fbdev, **[uncertain]**), Box64/Westonpack (**[uncertain]** on fbdev without DRM).
- Add a swap strategy (ext4 loop swapfile on SD, or a kernel with zram if the vendor kernel ever allows it).
- Add the `Needs GPU` badge logic and a per-port log viewer in Settings → Storage.

Acceptance: at least 4 of the 6 matrix categories run at playable speed. A port that runs out of memory returns to the UI with a toast instead of hanging.

### P3: Polish

- Upstream a `pocketos/` platform folder (`control.txt`, `PortMaster.txt`, `launch_hooks.txt`, `mod_PocketOS.txt`) and a `HM_PLATFORMS['pocketos']` entry to PortMaster-GUI, so the mod file survives updates without the runner re-copying it.
- Suspend during a port (SIGSTOP the PGID, blank fb0, then the normal sleep path).
- `EV_FF` rumble, a brightness hotkey, and armhf multilib (optional).
- Show port art (`gameinfo.xml`/screenshot) in Search and Recent Activity.

---

## 7. Risks and open questions (check on hardware)

1. **[verify on HW] Will Knulli's `pvrsrvkm.ko` load on our `kernel.bin`?** The vermagic matches, but Knulli's kernel build and the MustardOS-packaged kernel may differ in config. If it fails, the options are: (a) take `pvrsrvkm.ko` from the TrimUI stock firmware that matches our kernel exactly (DDK version unknown, so the userspace would have to match it), (b) switch to Knulli's kernel and DTB, or (c) software-only ports.
2. **[uncertain] Does the GE8300 fbdev EGL path coexist with the vendor `DISP2` framebuffer** when `pocketos-ui` has just released it? Can EGL double-buffer at 1024×768 (`yres_virtual` 1536) and pan correctly? This is the reason for the pan-reset rule in §4.2.
3. **[uncertain] SDL2 patch rebase** from Knulli's base SDL2 version to 2.28.5. Alternatively bump SDL2 with a `BR2_EXTERNAL` override.
4. **ALSA exclusivity:** the vendor codec probably has no `dmix` configured. Without the musicd `release` command, ports will fail to open audio. Also check that `pocket-musicd` reacquires the device cleanly afterwards.
5. **exFAT chmod/EPERM** behaviour of the vendor `exfat` driver (`CONFIG_EXFAT_FS`, Samsung-style). Most likely harmless.
6. **The `ANALOG_STICKS=0` misdetection** (§5.3) could hide dual-stick ports in the GUI's compatibility filter until it is patched.
7. **RAM (1 GiB, no zram):** Mono/FNA and large Godot titles may get killed by the OOM killer.
8. **TLS:** OpenSSL is required. Today libcurl is built with `TLS_NONE`, so `pocket-update check` over HTTPS cannot work either (outside this plan's scope, but adding OpenSSL fixes it).
9. **Blob licensing [uncertain]:** proprietary GE8300 userspace with no explicit redistribution grant. Knulli, muOS and spruce all ship equivalents.
10. **Docs drift found while researching:** `docs/ota-architecture.md` (and `AGENTS.md`) say the vendor kernel lacks squashfs/zstd. The kernel's embedded config shows `CONFIG_SQUASHFS=y` with XZ/ZSTD/LZ4, plus `BLK_DEV_LOOP`, `OVERLAY_FS` and `FUSE_FS`. Correct those docs separately.

---

## 8. File checklist (when implementing)

- `os/configs/common.config` — §3.1
- `os/Config.in`, `os/package/powervr-ge8300/{Config.in,powervr-ge8300.mk,egl.pc,glesv2.pc}` — §3.2
- `os/patches/sdl2/0001-add-pvr-ge8300-mali-fbdev-driver.patch` — §3.3
- `os/board/common/rootfs-overlay/{usr/lib/os-release,etc/board,roms/,etc/init.d/S08pocket-gpu,usr/libexec/pocketos/pocket-port-run,usr/libexec/pocketos/pocket-portmaster-install,usr/share/pocketos/portmaster/*}` — §3.4
- `os/board/common/rootfs-overlay/etc/init.d/S06pocket-growroms` (bind mount `/roms`, create `roms/ports`), `S99pocketos-ui` (handoff loop) — §3.5, §4.2
- `daemons/pocket-musicd/*` (`release`/`acquire`), `daemons/pocket-inputd/main.c` (MENU-hold watchdog, volume while a port runs) — §4.2, §4.3
- `frontend/src/core/launcher.{c,h}`, `frontend/src/domains/games/games_ports.{c,h}`, `frontend/src/main.c` (pan reset, `POCKET_RESUME`, software render hint), `frontend/Makefile` `SRCS` — §4
- `docs/INDEX.md` entry for this doc; `docs/ux/02-content-and-utility-apps.md` Ports section; `docs/empty-states.md` Ports copy

---

## 9. Sources

Repos were cloned shallow to a scratch directory and read only. No downloaded code was executed.

- PortMaster-GUI @ `c2020cc7e852d441a1749fd4edd176485b7dcaac` (2026-12-04), https://github.com/PortsMaster/PortMaster-GUI. Files read: `LICENSE` (MIT); `PortMaster/control.txt` (controlfolder/ESUDO/get_controls/GPTOKEYB); `PortMaster/device_info.txt` v0.2.9 (CFW/device probes, GPU/display/stick detection, capabilities, `device_info_<cfw>_<dev>.env` cache); `PortMaster/funcs.txt` (`pm_finish`, `pkill`); `PortMaster/utils/pm_launch.txt` (launch hooks); `PortMaster/PortMaster.sh`; `PortMaster/{trimui,muos}/*`; `PortMaster/mod_*.txt`; `PortMaster/libgl_default.txt`; `pylibs/harbourmaster/config.py` (`detect_paths`, `HM_TOOLS_DIR`/`HM_PORTS_DIR`/`HM_SCRIPTS_DIR` env overrides); `platform/__init__.py` (`HM_PLATFORMS`); `harbour.py:108`; `hm_install.py:25-41` (chmod skipped on non-ext fs); `hm_ports.py:181`; `info.py` (port.json schema); `readelf` of the bundled `gptokeyb`, `gptokeyb2`, `xdelta3`, `libinterpose` (glibc ≤ 2.29).
- PortMaster release `2026.11.17-0700` assets (GitHub API): `PortMaster.zip` 24.6 MB, `trimui.portmaster.zip`, `muos.portmaster.zip`.
- knulli-cfw/distribution @ `ab3a6809286b3cff1648fb8c96a0200bc869beb6` (branch `knulli-main`), https://github.com/knulli-cfw/distribution. Files read: `package/batocera/gpu/powervr-ge8300-driver/*`; `board/batocera/allwinner/a133/{patches,trimui-brick/patches}/sdl2/001-add-pvr-ge8300-mali-driver.patch`; `board/batocera/allwinner/a133/fsoverlay/lib/modules/4.9.191/{pvrsrvkm,dc_sunxi}.ko` (modinfo: vermagic, licence, DDK string); `fsoverlay/etc/init.d/rcS` (`pvrsrvctl --start`).
- knulli-cfw/ge8300-drivers @ `3213ecb88a9e9c6813a7a6aafe78da1f055aa050`, https://github.com/knulli-cfw/ge8300-drivers. Files read: `fbdev/glibc/` blobs, `aw_version` (DDK 1.19), README (extracted from `knulli-cfw/sonic_pad_os`).
- libsdl-org/SDL `release-2.30.x` and `SDL2` branch `src/video/` listings (no fbdev/mali backend).
- Knulli TrimUI Brick page, https://knulli.org/devices/trimui/brick/ (A133 / GE8300 / pvrsrvkm / BSP kernel).
- muOS PortMaster notes, https://muos.dev/installation/portmaster (no armhf ports on TrimUI). PortMaster install docs, https://portmaster.games/installation.html.
- PocketOS (this repo @ `a49ab6e`): `os/configs/common.config`, `output/.config`, `output/build/sdl2-2.28.5`, `output/images/kernel.bin` (ikconfig), `os/board/tui-brick-pro/{genimage.cfg,rootfs-overlay/etc/init.d/*}`, `daemons/pocket-inputd/{main.c,uinput_pad.c}`, `daemons/pocket-musicd/audio_engine.c`, `frontend/src/{main.c,domains/games/*,domains/media/media_session.h}`, `reference/mustardos/internal/{share/application/PortMaster/mux_launch.sh,script/var/runtime.sh,script/system/reset.sh,script/control/gamecontrollerdb.sh,device/tui-brick-pro/config/*}`.

---

## 10. Implemented (P1 groundwork)

Done in Dec 2026, tested on desktop only. Nothing below has run on a Brick Pro yet.

### 10.1 What exists

| Area | Files | Notes |
| :--- | :--- | :--- |
| Buildroot deps | `os/configs/common.config` | `BUSYBOX_SHOW_OTHERS`, `BASH`, `OPENSSL` + `LIBCURL_OPENSSL` (this also gives `pocket-update` HTTPS), `PYTHON3` with `PYC_ONLY`, `SSL`, `ZLIB`, `XZ`, `BZIP2`, `PYEXPAT`, `UNICODEDATA` (`idna`/requests need it), `PROCPS_NG` (`pgrep`/`pkill`), `UNZIP`. `libffi` (ctypes for PySDL2) comes in automatically. Estimated **+25 MiB** on the rootfs (plan §1). This is not measured yet: run `du -s output/target` before and after the next full build. |
| `/roms` and port HOME | `etc/init.d/S09pocket-ports` | Binds `/mnt/SD1/roms` to `/roms` and creates `roms/ports`, `.pocketos/home/{.local/share,.config,.cache}` and `.pocketos/logs/ports`. Idempotent. `stop` unmounts `/roms` before S06 unmounts the card. |
| CFW identity | `usr/lib/os-release` (`NAME=PocketOS`), `etc/board` (`TrimUI Brick Pro`) | The overlay replaces the os-release file that Buildroot writes (overlays are copied after `target-finalize` writes it). |
| Pad mapping | `usr/share/pocketos/portmaster/gamecontrollerdb.pocketos.txt` | The §5.2 line, marked **UNVERIFIED**. The runner exports it as `SDL_GAMECONTROLLERCONFIG(_FILE)`, and `mod_PocketOS.txt` prepends it to `sdl_controllerconfig`. |
| CFW mod file | `usr/share/pocketos/portmaster/mod_PocketOS.txt` | Sets `CUR_TTY=/dev/null`, the Godot 1024x768 options and `ANALOG_STICKS=2`, adds the mapping, and defines `pm_platform_helper`. The runner copies it into `$controlfolder` before every launch. |
| Installer | `usr/libexec/pocketos/pocket-portmaster-install` | Downloads the pinned `PortMaster.zip` **2026.11.17-0700** (24 642 993 bytes, SHA-256 `d96a921e…5402a4fef`, the digest the GitHub release API reports). Checks the SHA-256, unpacks into `<ports>/.pm-install`, then renames it to `<ports>/PortMaster`. It uses `SD1/updates/PortMaster.zip` instead when that file's checksum matches. It probes the network first so it can report "no network" honestly. Status goes to a key=value file. SIGTERM cancels and deletes the partial download. |
| musicd | `daemons/pocket-musicd/{main.c,audio_engine.[ch]}` | `RELEASE` saves the track and position, then calls `audio_shutdown()` (PCM closed). While released, `PLAY`/`TOGGLE`/`NEXT`/`PREV`/`SELECT`/`LIBSELECT`/`PLAYFILE`/`PLAYDIR`/`SEEK` reply `ERR released`. `ACQUIRE` calls `audio_init()` and reloads the same file **paused** at the saved position (it never auto-plays). Both commands are idempotent. `pocket-musicd --cmd <CMD>` is a client mode for shell scripts. |
| UI handoff | `frontend/src/core/launcher.[ch]`, `frontend/src/main.c` | See §10.2. `main.c` also pans fb0 back to `yoffset=0` on start, pins the software renderer, and reopens Games on `POCKET_RESUME=1`. |
| Ports tab | `frontend/src/domains/games/games_ports.[ch]`, `games_pm_install.[ch]`, hooks in `games_wall.c` and `game_overlay_screen.c` | The ports tab always shows. If PortMaster is missing, it shows a "get portmaster" empty state, and `A` starts the background installer (fork + `setsid`, status polled 4x a second, `A` cancels). It shows error and retry copy, and "no ports yet / open portmaster" once PortMaster is installed. `X` opens PortMaster from the grid. Cells say `port`, or `needs gpu` in red. Snapshot mode never downloads or launches (`POCKETOS_SNAPSHOT_PM_STATUS=<file>` renders a read-only status fixture). |
| Supervisor | `etc/init.d/S99pocketos-ui` | On exit 86 with `/run/pocketos/launch` present, it runs `pocket-port-run`, deletes the launch file and restarts the UI with `POCKET_RESUME=1` (for that one start only). `stop` kills a running port's process group first. |
| Runner | `usr/libexec/pocketos/pocket-port-run` (bash) | Only accepts scripts under `/roms/ports` or `/mnt/SD1/roms/ports` (resolved with `readlink -f`). It sends `RELEASE`, sets the port environment (HOME/XDG on SD, `HOTKEY=guide`, `PYSDL2_DLL_PATH`, `ESUDO=""`, mapping, GPU hook), patches `ANALOG_STICKS` in the `device_info_*.env` cache, then runs `setsid bash script` (pid = pgid, written to `/run/pocketos/port.pgid`) and logs to `SD1/.pocketos/logs/ports/<name>.log` (newest 5 kept). Cleanup: SIGTERM then SIGKILL to the group, `pkill -9 -f gptokeyb`, unmount everything mounted under the ports dir, `ACQUIRE`, then write `/run/pocketos/port-result`. |
| Quit hotkey and volume | `daemons/pocket-inputd/port_watchdog.[ch]` (GPL-3.0-only) | Active only while `port.pgid` exists. **MENU+START**, or **holding MENU for 2 s**, sends SIGTERM to the group, then SIGKILL after 3 s. Volume and brightness: §13. |

### 10.2 Handoff contract (UI ↔ supervisor ↔ runner)

1. **A** on a port (or PortMaster): `games_port_launch()` refuses in snapshot mode, while a PortMaster download runs, or when `launcher_port_display_ready()` is 0. Otherwise it calls `media_stop_active()` (Unified Media Session) and sends `RELEASE` to musicd.
2. It writes `/run/pocketos/resume`: `domain=games`, `tab=<wall tab system index>`, `sel=<cursor>`.
3. It atomically (tmp + rename) writes `/run/pocketos/launch`: `kind=port`, `script=<abs path>`, `name=<basename>`. It records the launch as **Recent only** (`REC_GAME`, sub `Ports`), never Continue.
4. The main loop exits and returns **86** (`LAUNCHER_EXIT_HANDOFF`). If writing the handoff files fails, the UI sends `ACQUIRE` and shows a toast.
5. The supervisor runs `pocket-port-run /run/pocketos/launch`, deletes the launch file, and starts the UI with `POCKET_RESUME=1`.
6. The UI reopens Games, restores the tab and cursor, and deletes `resume`. It reads `port-result` (`exit=<code>`, `log=<path>`) and shows a toast for a non-zero exit, except 130/137/143 (quit by hotkey).

The run dir is `$POCKET_RUN_DIR` (default `/run/pocketos`). If it is not writable (desktop), the launch is refused with "launch needs the device supervisor".

### 10.3 GPU degrade path

`launcher_port_display_ready()` is 1 only when **both** of these hold: `/run/pocketos/gpu` starts with `1` (written by `S08pocket-gpu` from `os/package/brick-pro-vendor`, see `docs/brick-pro-gpu.md`), **and** the shared `libSDL2` has the `mali` video driver compiled in (`SDL_GetVideoDriver`). Stock Buildroot SDL2 2.28.5 has only `dummy`; PocketOS now patches in `mali` (§11), so on a Brick Pro with the GPU option both conditions hold. Without them every port shows `needs gpu`, the empty state adds "no gpu display driver yet: ports cannot run on this build", and A refuses with a toast. Downloading PortMaster still works.

`POCKET_PORTS_FORCE=1` in the UI environment overrides the check for device experiments.

**The hook for the GPU work:** land the Knulli-style SDL2 `mali` patch and the `HAS_LIBEGL`/`HAS_LIBGLES` staging bits (`docs/brick-pro-gpu.md` §5). After that the check passes without any UI change. The runner exports `SDL_VIDEODRIVER=mali` when `/run/pocketos/gpu` is `1`, and sources `/etc/pocketos/port-env.d/*.sh`, where a package can add `LD_LIBRARY_PATH`, gl4es `LIBGL_*` and other variables.

### 10.4 Verified on desktop

- Zero-warning builds and `./scripts/check-architecture.sh` pass. `sh -n`/`bash -n` pass on all new scripts.
- `RELEASE`/`ACQUIRE` were tested against a private `pocket-musicd` (`POCKET_MUSIC_SOCK`, no audio files, and also `POCKET_DEMO=1`). Results: idempotent, audio commands are refused while released, and the position is kept and paused after `ACQUIRE`.
- The watchdog was tested with a fake port process group. Hold MENU: SIGTERM after about 2 s. MENU+START: immediate. A group that ignores SIGTERM gets SIGKILL 3 s later.
- End to end with a stand-in UI built on `core/launcher.c`: handoff (exit 86), then `pocket-port-run`, a SIGTERM to the pgid, cleanup, `port-result` `exit=143`, and resume of `tab`/`sel`. A script outside the ports dir, or a symlink pointing out of it, is refused (code 126).
- Installer: one real download of the pinned zip to a scratch dir gave a matching SHA-256, a clean unpack (`PortMaster/PortMaster.sh`, about 41 MiB unpacked) and the mod file copied in. The scratch copy was then deleted. The checksum-mismatch, offline-zip and "no network" paths were tested with small fixtures.
- Ports tab snapshots were taken in all 3 themes with a scratch `POCKET_ROMS_DIR`: not installed, downloading, error, installed with no ports, and a grid with ports.

### 10.5 Still needs a device (or the GPU work)

- Everything marked [verify on HW] in §§3–7: `S09` bind mount, the exFAT chmod behaviour, the pad mapping (`testcontroller`), `device_info.txt` output and the `ANALOG_STICKS` cache patch format, squashfs runtime mounts and their cleanup, ALSA being free after `RELEASE`, `ACQUIRE` restoring the device, and volume keys during a port.
- The PortMaster GUI and any port drawing at all needs the SDL2 `mali` driver (§10.3).
- The measured rootfs size of the new packages (next full build).
- Not done: `EV_FF` rumble, suspend during a port, a Settings toggle for the confirm button, port art.

---

## 11. GPU SDL2 and first device run (2026-12-12)

Verified on a Brick Pro (192.168.1.x dev unit), PortMaster `2026.11.17-0700`.

### 11.1 What changed

| Area | Files | Notes |
| :--- | :--- | :--- |
| SDL2 `mali` driver | `os/patches/sdl2/0001-video-add-fbdev-egl-mali-driver.patch`, `os/package/brick-pro-vendor/brick-pro-vendor.mk` | fbdev EGL backend for the PVR NULL window system + GLES2 renderer; details in `docs/brick-pro-gpu.md` §5. `launcher_port_display_ready()` needed no change (driver name `mali`). |
| Dev loop | `scripts/build-image.sh --dev=sdl2`, `scripts/push-dev.sh --build=sdl2` | dirclean + re-patch; a pushed `libSDL2` restarts the UI. |
| PNG in SDL2_image | defconfig `BR2_PACKAGE_LIBPNG=y` | the PortMaster GUI loads its theme PNGs through SDL_image ("Unsupported image format" before). |
| Libraries ports expect | defconfig `LIBXML2`, `OPENAL`, `LIBVORBIS`, `ZSTD` | Armagetron Advanced needs `libxml2.so.2`; the LÖVE 11.5 runtime (which PortMaster also runs at start) needs `libopenal.so.1`. Ports bundle most other libs in `libs.aarch64`. |
| `mod_PocketOS.txt` | overlay | No longer exports `sdl_controllerconfig`. `control.txt`'s `get_controls` fills it with the whole 470 KB `gamecontrollerdb.txt`; exported, it made every exec fail with `E2BIG` (`tee: Argument list too long`). The mod now wraps `get_controls`: our pad line goes first in `/tmp/gamecontrollerdb.txt`, `$sdl_controllerconfig` is just our line, `ANALOGSTICKS=2`, `LOWRES=N`. |
| `pocket-port-run` | overlay | Copies the mod file into the control folder also when the script is `PortMaster/PortMaster.sh` itself (it used to look in `PortMaster/PortMaster`); exports `PM_CUR_TTY=/dev/null` and a default `POCKET_MUSIC_SOCK`; cleanup also unmounts binds under the port `$HOME` (Armagetron binds `~/.armagetronad`). |

### 11.2 Device results

- `device_info.txt`: `CFW_NAME PocketOS`, `DEVICE_NAME TrimUI Brick Pro`, `DEVICE_CPU a133plus`, `GPU_DRIVER powervr`, `DISPLAY 1024x768 (4:3) @ 60Hz`, `CFW_GLIBC 238`, `ANALOG_STICKS 0` (the runner and mod file override it to 2; harbourmaster then reports `analogsticks: 2`).
- Games › ports › open portmaster: the UI hands over (exit 86), PortMaster draws fullscreen through `mali`/GLES2, downloads its port lists, is driven with the pad (D-pad, A = SDL `a` = bottom face button with the positional mapping), installs Armagetron Advanced, and on Exit the UI comes back on the ports tab with the new port on the shelf. `/roms/ports` has no stale mounts afterwards.
- **Apotris** (native SDL2 + gptokeyb, ready to run) launched from the ports shelf: fullscreen on the GE8300, reacts to the pad, owns the ALSA PCM (musicd had released it), and after SIGTERM to its process group (what the inputd quit hotkeys send) the runner logged `exit 143`, gptokeyb was gone, and the UI came back on the same shelf cell.
- **Armagetron Advanced** and **2048** did not start in this first run (`libpulse-simple.so.0`, no `retroarch`); both run since §12.
- `PocketOS-Gamepad` mapping verified with an SDL test: raw b0..b3 = south/east/north/west, b8 select, b9 start, b10 menu, hat 0 = D-pad.
- Screenshots: read `/dev/fb0` at the page the display engine scans out (`crop[0,y,…]` in `/sys/class/disp/disp/attr/sys`).

### 11.3 Still open

- **Quit hotkeys and volume during a port** (`pocket-inputd` watchdog) need a physical-button test: injected events on the uinput node do not pass through `pocket-inputd`.
- **Confirm button:** done in §12.2 (default A = right, Settings toggle).
- **Per-port library gaps:** see §12.4; check new ones with `LD_TRACE_LOADED_OBJECTS=1 /lib/ld-linux-aarch64.so.1 ./binary`.
- Audio inside ports: the PCM opens (Apotris); not checked by ear.
- In-process libretro games were not re-tested after the SDL2 change (no ROMs on the test unit); the UI still uses SDL's `dummy` driver and software renderer, so they take the same path as before.

---

## 12. Compatibility pass (2026-12-12)

Goal: PocketOS behaves like a supported PortMaster CFW. Everything below was checked on the Brick Pro.

### 12.1 Contract audit (what PortMaster expects from a CFW)

Read as data from PortMaster `2026.11.17-0700` (`control.txt`, `funcs.txt`, `device_info.txt`, `libgl_*.txt`, `mod_*.txt`, `pylibs/harbourmaster/platform/`). Values seen by a port on PocketOS (sourced `control.txt` + `mod_PocketOS.txt` + `get_controls`):

| Item | Value on PocketOS | Source |
| :--- | :--- | :--- |
| `directory`, `controlfolder` | `roms`, `/roms/ports/PortMaster` | control.txt (S09pocket-ports binds `/roms`) |
| `ESUDO` / `ESUDOKILL` / `ESUDOKILL2` | empty / `-1` / `-1` | control.txt ("No sudo present": we run as root) |
| `GPTOKEYB`, `GPTOKEYB2` | `$controlfolder/gptokeyb -1`, `env LD_PRELOAD=…libinterpose.aarch64.so …/gptokeyb2 -1` | control.txt |
| `DEVICE_ARCH`, `DEVICE_NAME`, `DEVICE_CPU` | `aarch64`, `TrimUI Brick Pro` (`/etc/board`), `a133plus` | device_info.txt |
| `DISPLAY_WIDTH`×`HEIGHT`, `ASPECT_X:Y`, orientation | 1024×768, 4:3, 0 | device_info.txt (fb0 modes) |
| `CFW_NAME`, `CFW_VERSION`, `CFW_GLIBC` | `PocketOS`, `0.1.0`, `238` | `/usr/lib/os-release` |
| `GPU_DRIVER` | `powervr` | device_info.txt |
| `ANALOGSTICKS` / `ANALOG_STICKS` | 2 / 2 | mod file + runner cache patch (device_info alone says 0) |
| `DEVICE_CAPABILITIES` | `1024x768 1gb 4:3 aarch64 analog_0 analog_1 analog_2 hires power restore rumble` | runner patches the cache (harbourmaster filters ports on it) |
| `LOWRES` | `N` | mod file |
| `raloc` / `raconf` | `/usr/bin` / empty | mod file; port scripts default to the same for unknown CFWs |
| `CUR_TTY`, `PM_CUR_TTY` | `/dev/null` | mod file, runner (no fbcon) |
| `SDL_GAMECONTROLLERCONFIG(_FILE)`, `sdl_controllerconfig` | our pad line; `/tmp/gamecontrollerdb.txt` with our line first | mod file wraps `get_controls` |
| `weston_dir`, `JAVA_HOME`, `LIBGL_*` | set by the port scripts themselves (`/tmp/weston`, runtime dirs, `libgl_default.txt`) | — |
| Functions `pm_platform_helper`, `pm_finish`, `pm_message`, `pm_gptokeyb_finish`, `get_controls`, `bind_directories` | all defined (`pm_platform_helper` by our mod file, the rest by funcs.txt) | — |
| `/roms/ports`, `$controlfolder/libs/*.squashfs` | exFAT on SD, loop-mounted squashfs works as root (`PM_CAN_MOUNT=Y`) | kernel SQUASHFS (xz/zstd/lz4), LOOP |
| harbourmaster platform | `HM_PLATFORMS['pocketos']` does not exist, so `PlatformBase` (`default`) is used: no gamelist writing, no frontend refresh. The ports shelf rescans on resume, so nothing is lost. | platform/__init__.py |

GL4ES: `libgl_default.txt` (used for unknown CFWs, identical to muOS's) sets `LIBGL_ES=2 LIBGL_GL=21 LIBGL_FB=4` because `/dev/dri/card0` exists. With SDL creating the context through our `mali` driver this works (Armagetron, below); no `libgl_PocketOS.txt` is needed.

### 12.2 Buttons: "port buttons" setting

- Default **A right** (PocketOS layout, label-matched): `usr/share/pocketos/portmaster/gamecontrollerdb.pocketos.txt` = `a:b1,b:b0,x:b2,y:b3`. **A bottom** (Xbox layout, positional): `gamecontrollerdb.pocketos-xbox.txt` = `a:b0,b:b1,x:b3,y:b2`.
- Settings › buttons › **a and b in ports** (`a right` / `a bottom`), pref `port_buttons` in `settings.conf` (`core/prefs.c`, `settings_data.c`, `settings_prefs.c`). `pocket-port-run` reads it at each launch and exports `POCKETOS_PAD_DB`; `mod_PocketOS.txt` uses that file.
- Verified: PortMaster GUI with the default: right button enters a list, bottom button goes back. Switching the pref swaps the file (runner test).

### 12.3 `retroarch` for libretro-core ports

PortMaster libretro ports run `$raloc/retroarch $raconf -L <core>.so [content]`. PocketOS ships no RetroArch; `/usr/bin/retroarch` (overlay) is a shim that `exec`s `pocketos-ui` in **direct mode**: `POCKET_DIRECT_CORE`/`POCKET_DIRECT_CONTENT` + a private run dir with `domain=games`, so the UI opens Games and `games_direct.c` starts the core at once through the normal in-process host (`game_overlay_play()`, the same path as library games: pause drawer, save states, quick resume, mixer). Quitting the game ends the process (an `SDL_QUIT` event), back to the port script (`pm_finish`), then the runner and the real UI. The host gained "no content" support (`retroarch_start(core, tag, "")` calls `retro_load_game(NULL)`), needed by 2048. The pause drawer shows the game as a `ports` game. Unknown RetroArch options (`--config`, `-f`, `-v`…) are ignored.

### 12.4 Libraries ports expect from the firmware

Added to the defconfig (all small; ~5.4 MiB on the rootfs in total, measured on the device): `libpng` (SDL2_image PNG), `libxml2`, `openal`, `libvorbis`/`libogg`, `zstd`, `libsndfile`, `mpg123`, `libtheora`, `libevdev`, plus **`pocketos-pulse-simple`** (`os/package/pocketos-pulse-simple`): our own `libpulse-simple.so.0` (PULSE_0 symbol versions) that plays through ALSA. Bundled `libfluidsynth`/`libmikmod` link `libpulse-simple` with `BIND_NOW`, so they fail to load without it; PocketOS runs no sound server, and no daemon was added. `libglib-2.0`, `libdbus-1`, `libjpeg.so.8`, `libz` were already there. Not provided, because only optional modules want them: `libavahi-*`, `libgnutls`, `libgmp` (westonpack VNC/RDP backends), `libmali` (Mali-only path of westonpack).

### 12.5 Runner fixes from this pass

- Wi-Fi power save is switched off while a port runs (`pocket-net wifi-powersave off`); the UI re-applies its own wish when it returns. See §12.7.
- Cleanup also unmounts runtimes mounted outside the ports folders: any squashfs whose loop backing file is in a ports folder (westonpack mounts `weston_pkg` at `/tmp/weston`; Godot ports mount at `$HOME/godot`).

### 12.6 Compatibility table (Brick Pro, 2026-12-12)

| Port | Runtime / stack | Result |
| :--- | :--- | :--- |
| PortMaster GUI | Python 3 + PySDL2, SDL2 `mali` + GLES2 renderer | works: downloads, installs, A/B layout per setting |
| Apotris | native SDL2 + gptokeyb | works: picture, input, ALSA |
| SDL Sopwith | native SDL2 + SDL2_ttf | works, ALSA open |
| Armagetron Advanced | GL4ES + bundled SDL 1.2 (sdl12-compat) + SDL_mixer 1.2 (fluidsynth, mikmod) | works: 3D at 59 fps, menus with the pad, sound device open (needed libxml2, libsndfile, pulse-simple shim) |
| Dino Love2D | LÖVE 11.5 (PortMaster `runtimes/love_11.5`) | works (needed libmpg123, libtheoradec, OpenAL) |
| Turbo Table Tennis | Godot 3.5 FRT (`frt_3.5.2.squashfs`, loop mount) | works |
| OpenDefender | GameMaker (`gmloadernext`) | works |
| XSkat | X11 app through westonpack (`weston_pkg_0.2.squashfs`, crusty SDL2 backend) | works (needed libevdev) |
| 2048 | libretro core through `/usr/bin/retroarch` shim | works: plays, pause drawer, quit returns to the port script and the UI |

Not tested (size or time): Godot 4 + westonpack, Java (zulu) ports, Mono/FNA, Ren'Py, Qt eglfs. They use the same mounts and the same GLES/SDL path, so the likely failures are missing libraries (check as in §11.3) or RAM (1 GiB, no swap).

### 12.7 Downloads

harbourmaster downloads with `requests.get(…, timeout=(30, 10))` (hard-coded; PortMaster replaces its own files on update, so we do not patch it). On the device, with radio power save off, the 94 MB `images.zip` downloads in 66 s through PortMaster's own `requests` with at most 2.3 s between chunks; `curl` takes 129 s with no 10 s stall. The earlier "Read timed out" errors happened while power save was on (the UI had been idle with the screen off before the launch). The runner now turns power save off for the port's lifetime. A timeout that still happens on a weak network is on PortMaster's side (no retry, 10 s read timeout).

### 12.8 Quit and volume keys inside a port

Code path (`daemons/pocket-inputd/main.c`, `port_watchdog.c`): `port.pgid` in `/run/pocketos` (inotify) arms the watchdog; it reads the **physical** GPIO line events (not the uinput pad), so events injected into `PocketOS-Gamepad` cannot trigger it, and it was not triggered in testing. Quit sends SIGTERM to the port's process group, then SIGKILL 3 s later; the runner logged exit 143 and cleaned up when the same SIGTERM was sent by hand. `pocket-port-volume up/down` was run on the device: digital volume 14 → 10 → 14.

**For the user to confirm with real buttons** (in any port, e.g. Apotris):
1. **MENU + START** together: the port quits within ~1 s and PocketOS comes back on the ports shelf.
2. Hold MENU: not any more, see §13.1.
3. **VOL+ / VOL−**: the game gets louder / quieter (no on-screen bar while a port runs).
4. Optionally gptokeyb's own combo (MENU + START, `HOTKEY=guide`) in ports that use gptokeyb: same as 1.

### 12.9 Upstream "supported CFW" registration

PortMaster has no registration step; support is code in PortMaster-GUI. A PocketOS contribution would need: a CFW detection branch in `device_info.txt` (it already detects us through `/usr/lib/os-release` `NAME=PocketOS`); `mod_PocketOS.txt` and optionally `libgl_PocketOS.txt` in the PortMaster folder (today our runner copies the mod file in before each launch); a `pocketos/` folder with `control.txt`, `launch_hooks.txt`, `PortMaster.txt` like `trimui/` and `muos/`; a `HM_PLATFORMS['pocketos']` Python platform class (for example a `ports_changed()` hook); and ideally a stick-count hook (device_info.txt only trusts DT joypads, ADC daemons and non-virtual evdev, so it sees 0 sticks behind our uinput pad). Until then the runner-side patches above keep it working.

---

## 13. Volume and brightness in a port (2026-12-28)

The owner: the levels set in a port should stay after it, and there should be a bar. Persistence is the firmware's job (PortMaster has nothing for it).

- **Before the port** (`frontend/src/core/port_levels.c`, called at the end of `main.c`): the UI leaves `<run>/volume`, `<run>/light`, `<run>/mute-switch` (the side switch silences the speaker) and `<run>/bars`: pictures of its own bar for every level the keys can reach, packed (31 pictures, about 370 KB in memory, 9 ms on the computer).
- **During the port** (`daemons/pocket-inputd/port_levels.c`): `VOL +/-` 5 % a step, held it repeats; `MENU` + `VOL +/-` brightness, 10 %. Same steps and curves as the UI. No program is started for a step any more (`pocket-port-volume` is gone). A mute by hand ends with a step, the side switch wins and the bar says so. Over 100 % is a boost of our own players: a port has none, the saved level stays unless a key is pressed.
- **The bar** (`port_osd.c`): a display layer of its own above `/dev/fb0`, as the UI's HUD over games, so the port's page is not touched. Where the layer is taken, there is no bar and the keys still work.
- **After the port:** `<run>/port-levels` holds only what was changed; the UI takes it over at its start, saves it and deletes the file. The daemon never writes `settings.conf`: two writers could damage it. A port's own workaround script that edits `settings.conf` is not needed any more.
- **Tests:** `scripts/test-port-levels.sh`. On the handheld (2026-12-28) with a GLES program of our own through the `mali` driver: bar shown, gone after 1.6 s, 60 to 61 pictures a second and none late; levels taken over and saved by the real UI. **Not yet:** real buttons in a real port, a port that drives the display in another way, bluetooth sound in a port.

### 13.1 Power button, battery, side switch, rumble, memory (2026-12-28)

All in `pocket-inputd` (the UI is not running) and the runner; the numbers and words are the UI's.

- **Power button** (`port_rest.c`): a press stops the port (`SIGSTOP` to its group), turns the screen off, the amplifier too, and holds the CPU at its lowest speed; after two minutes the panel's own power goes as well. The next press goes on. No other button does anything meanwhile, and what was held is let go first. There is no lock screen and no power menu over a port. The key is grabbed while a port runs.
- **Quit** (`port_watchdog.c`): MENU + START. Holding MENU for 2 s no longer quits (2026-12-28): MENU is held for the brightness too, so games closed on the way to the dark steps and it looked like a crash. After a second of MENU alone the screen says "MENU + START closes the game". Settings still has "Hold modifier to quit" (`hold_quits` in `hotkeys.conf`; the old `quit_hold`, written with every save, is ignored), off unless switched on, and never while another button is down. The port's log says why PocketOS closed it.
- **Battery** (`port_rest.c`): looked at every 30 s. A line at 10 % and 5 %; at 2 % three times in a row, not plugged in, the port is ended (`SIGTERM`) and the UI turns the handheld off as usual.
- **Side switch** (`port_side.c`): every function of Settings works at once, with its line on the screen. "Lock buttons" also stops the port, as it pauses a game. What the switch means comes from `<run>/port-side`, the lights from `<run>/leds-lit.conf` and `leds-dark.conf`; the UI writes them before the port.
- **Rumble** (`rumble.c`): the pad offers `FF_RUMBLE`; the motor (GPIO227, `RUMBLE` in `device.conf`) is only on or off, so a weaker rumble is short pulses. It stops with the effect, with the port, and when the port stands still.
- **Memory** (`pocket-port-run`): a 384 MB swap file in the system slot (`/var/lib/pocketos/port-swap`) while a port runs, swappiness 20 to spare the card. Measured with a program that takes more and more: ended at about 850 MB without, at about 1150 MB with it. Skipped when the slot has less than 512 MB free. zram would need a kernel module: the vendor kernel has none and its source is not here. If memory runs out after all the port is the one to end, and the UI says so.
- **Play time:** the runner did not hand its result over after a normal end (the file was only written with a reason in it), so time in ports was never counted. Fixed; the time a port stood still does not count.
- **Bluetooth:** the volume keys set the bluetooth volume and leave the speaker's amplifier off, as the UI does. Not tried with real headphones.
- **Tests:** `scripts/test-port-levels.sh`, `scripts/test-port-run.sh`.

### 13.2 What is still missing for ports

| Gap | Now | Way |
| :--- | :--- | :--- |
| Not tried | Godot 4, Java, Mono / FNA, Ren'Py | one free port of each |
| 32-bit ports | no armhf libraries | muOS has none on TrimUI either; leave it |
| Upstream | PortMaster knows us only through our mod file | a pull request to PortMaster-GUI |
| Rumble in our own games | the libretro rumble call is not answered | `retroarch*.c`, then a switch in the settings |

## 14. PortMaster in the look of PocketOS (2026-12-30, for 1.0.4)

- **What:** a theme for PortMaster's own app, approved by the owner (`docs/portmaster-mock.html`): our type, colours, keys and one picture per page. No fork; PortMaster's words stay its own.
- **Files:** `usr/share/pocketos/portmaster/theme/pocketos/` in the image, made by `scripts/gen-portmaster-theme.py` (change it there, never the JSON).
- **How it gets on the card:** `pocket-port-run` calls `pocket-portmaster-theme` before PortMaster starts. It copies the theme to `PortMaster/themes/pocketos` when it is missing or older than ours, and chooses it once, only while the standard theme is set (marker `config/.pocketos-theme`). Another theme picked in PortMaster stays. PortMaster falls back to its standard theme automatically when ours can't be loaded.
- **Checked on the computer:** 28 pages drawn by the real PortMaster 2026.11.17, `scripts/test-port-run.sh` (new, older, another theme, broken settings file). Not seen on the handheld yet.
- **Only with a fork:** other words in PortMaster's rows, an Update key, no question on leaving.
