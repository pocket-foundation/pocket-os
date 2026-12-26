# PocketOS

Open-source firmware for the **TrimUI Brick Pro**: games, music, videos, photos and books, made for buttons.

**Just want to use it?** Downloads, install steps and help: [pocket-os-releases](https://github.com/pocket-foundation/pocket-os-releases). This repository is the source: one commit per release.

## What it is

- **Device:** TrimUI Brick Pro (Allwinner A133P, 4 × Cortex-A53, PowerVR GE8300, 1024 × 768, no touch). Other handhelds can be added: `devices/README.md`.
- **System:** Buildroot, a native C11 / SDL2 interface (`frontend/`), small daemons in C and Rust (`daemons/`), no desktop and no browser on the handheld.
- **Games:** libretro cores inside the interface, with our own speed work for PSP ([`docs/psp-performance.md`](docs/psp-performance.md)) and Dreamcast ([`docs/dreamcast-performance.md`](docs/dreamcast-performance.md)); save states, rewind, cheats, covers, play time, PortMaster.
- **Media:** music, videos (hardware H.264), photos, EPUB, PDF and comics, and a web companion for phone and computer.
- **Updates:** signed, two system slots, back to the version before when a new one does not start ([`docs/ota-architecture.md`](docs/ota-architecture.md)).

**Building a card image needs files that are not here:** the vendor's boot files and drivers for the GPU and Wi-Fi (`device/brick-pro-vendor`), which we may not hand out as source ([`NOTICE`](NOTICE)). The desktop preview below builds and runs without them.

## Quickstart (Desktop Preview)

### Prerequisites
Install `gcc`, `make`, `pkg-config`, `sdl2`, `freetype2`, `mpv` (`libmpv`), and `alsa-lib`.

```bash
# 1. Verify architecture boundaries & build all binaries (-Wall -Wextra -Werror)
./scripts/check-architecture.sh

# 2. Launch desktop preview (override media paths as needed)
POCKET_MUSIC_DIR=./file_explorer/sd1/musics \
POCKET_VIDEO_DIR=./file_explorer/sd1/videos \
POCKET_FILES_ROOT=./file_explorer \
./scripts/run-desktop.sh
```

### Desktop Keybindings

| Handheld Button | Keyboard | Action |
| :--- | :--- | :--- |
| D-Pad | Arrow keys | Navigate / adjust |
| `A` / `B` | `Enter` or `Z` / `Esc`, `X`, `Backspace` | Confirm / Back |
| `X` / `Y` | `C` / `V` | Context (Fullscreen, File Ops) / Secondary (Queue, Select) |
| `L1` / `R1` | `Q` / `E` | Switch tab / Prev-Next track |
| `L2` / `R2` | `[` / `]` | Page jump / Video chapter |
| `SELECT` / `START` | `Tab` / `M` | Toggle Now Playing / Settings |
| `F` / `L3` | `F` / `/` or `S` | Quick Settings / Global Search |
| Play/Pause / Vol | `Space` / `+` `-` | Toggle active media / Master Volume |
| Theme / Quit | `T` / `Ctrl+Q` | Cycle theme / Quit |

## Build & Flash to SD Card (TrimUI Brick Pro)

Requires `podman` (preferred, rootless) or `docker`. Downloads (`build/dl`), compiler cache (`build/ccache`), and the build container (`pocketos-builder-ctr`) are reused automatically across builds.

```bash
# First full ARM64 A/B image + OTA package + safe interactive flash to /dev/sda
# (macOS: the card's /dev/diskN (run the script without one to list removable disks))
./scripts/flash-sdcard.sh --build /dev/sda

# Fast incremental rebuild (PocketOS packages + rootfs + OTA tar only) & flash
./scripts/flash-sdcard.sh --fast /dev/sda

# Build standalone OTA update bundle (.update.tar + SHA256SUMS)
./scripts/build-update.sh
```

## Repository Structure

```text
├── frontend/               # Native C11/SDL2 UI (core/, shell/, domains/)
├── daemons/
│   ├── pocket-inputd/      # 250 Hz Sunxi GPIO + /dev/i2c-3 Hall sticks -> uinput
│   └── pocket-musicd/      # Background miniaudio playback daemon + Unix socket IPC
├── os/                     # Buildroot external tree (defconfig, packages, genimage, OTA)
├── scripts/                # check-architecture.sh, run-desktop.sh, build-image.sh, build-update.sh, flash-sdcard.sh
├── docs/                   # Architecture, hardware notes, OTA design, interactive UI preview
└── file_explorer/          # Local test media skeleton (.gitkeep tracked; media/ROMs gitignored)
```

## Documentation

See [`docs/INDEX.md`](docs/INDEX.md) for the full documentation map, including [`docs/ota-architecture.md`](docs/ota-architecture.md), [`docs/brick-pro-hardware.md`](docs/brick-pro-hardware.md), and [`docs/common-workflows.md`](docs/common-workflows.md).

## Support PocketOS

PocketOS is free and open source. **Every public release is free, and no feature will ever be supporter-only.**

If you want to help: [ko-fi.com/tonysong](https://ko-fi.com/tonysong). It pays for the devices, SD cards and servers used to build and test PocketOS.

Donations support PocketOS's own work and hardware. They do not buy PocketOS or any bundled emulator core; each core keeps its own licence (see [`docs/libretro-cores.md`](docs/libretro-cores.md#licences)).

## License

PocketOS is licensed under the **GNU Affero General Public License v3.0 only** (`AGPL-3.0-only`); see [`LICENSE`](LICENSE) and [`NOTICE`](NOTICE). `daemons/pocket-inputd` is `GPL-3.0-only` (derived in part from MustardOS/muOS; see its `NOTICE`). Third-party components in built images keep their own licences; run `make legal-info` in the Buildroot output to collect them.
