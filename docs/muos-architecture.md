# MustardOS (muOS) Architecture Teardown for TrimUI Brick Pro

This document summarizes how **MustardOS (muOS)** brings up and runs on the **TrimUI Brick Pro (`tui-brick-pro`)**, based on inspection of `MustardOS/internal` and `MustardOS/frontend`.

---

## 1. High-Level System Architecture

muOS is split cleanly into two core repositories:
1. **`MustardOS/internal`** — OS glue: device configs (`device/<board>/config/`), emulator control profiles (`device/<board>/control/`), vendor boot/kernel/DTB packages (`device/<board>/package/`), kernel modules (`device/<board>/module/`), and POSIX shell scripts (`script/init/`, `script/device/`, `script/system/`, `script/launch/`).
2. **`MustardOS/frontend`** — Native C/C++ userspace:
   - **`input/` (`muinput`)**: Low-level hardware input daemon that reads raw GPIO/I2C/evdev and exposes a unified virtual `uinput` gamepad (`muOS-Keys`).
   - **`mugl/`**: 32-bit/64-bit OpenGL ES 2.0 client/server forwarder for proprietary PowerVR GE8300 blobs.
   - **`emmc/`**: Late-probe kernel module (`tui_emmc.ko`) for TrimUI internal eMMC.
   - **`module/`, `common/`, `retro/`, `stage/`, `terminal/`, `video/`**: Native C/C++ frontend UI, libretro host, overlay staging, terminal, and media player.

---

## 2. Boot Chain & Storage Layout

### Boot Package (`device/tui-brick-pro/package/`)
muOS reuses the vendor Allwinner A133P boot chain and Linux 4.9 kernel:
- `u-boot.fex`, `boot_package.fex`, `boot_package.cfg` — Allwinner SPL / U-Boot
- `monitor.fex`, `scp.fex` — ARM Trusted Firmware (ATF) & System Control Processor firmware
- `kernel.bin` — Vendor Linux 4.9 `aarch64` kernel
- `ramdisk.img` — Initial ramdisk
- `sunxi.dtb` / `sunxi.dts` / `sunxi.fex` — Brick Pro Device Tree

### SD Card Partition Layout (`mmcblk0`)
| Partition | Role | Notes |
| :--- | :--- | :--- |
| `mmcblk0p4` | **Boot** | Kernel, DTB, boot assets (`storage/boot/num = 4`) |
| `mmcblk0p5` | **Rootfs** | Linux root filesystem (`storage/root/num = 5`) |
| `mmcblk0p6` | **ROMS** | User content / ROMs partition (`storage/rom/label = ROMS`, `num = 6`) |

### Internal eMMC Safety (`tui_emmc.ko`)
- In the SD-boot DTB, the internal 8 GB eMMC controller (`/soc@03000000/sdmmc@04022000`, `sdc2`) is kept `status = "disabled"`.
- This guarantees the SD card always enumerates as `mmcblk0` and prevents accidental writes to stock eMMC.
- If internal eMMC access is explicitly needed at runtime, `insmod tui_emmc.ko` dynamically allocates and registers the `sdmmc@04022000` platform device.

---

## 3. Input Subsystem (`muinput`)

Rather than relying on TrimUI's closed-source `trimui_inputd`, muOS implements a clean native C backend (`frontend/input/devices/tui-brick-pro/brick_pro.c`):
- **Board detection:** Probes `access("/dev/i2c-3", F_OK) == 0` (priority 100) to distinguish `tui-brick-pro` from the stickless regular `tui-brick`.
- **Polling loop:** Runs at **250 Hz** (`poll_interval_us = 4000`).
- **Buttons, D-Pad, L3/R3, FN switch:** Read directly via memory-mapped **Sunxi GPIO** (`sunxi_gpio_input`, active-low).
- **Dual Hall-Effect Analog Sticks:** Polled over **I2C** (`/dev/i2c-3`, Left=`0x29`, Right=`0x28`, register `0xB0`, 12-bit big-endian X/Y, inverted).
- **Virtual Gamepad Output:** Emits a single standardized `uinput` device (`muOS-Keys`, `BUS_VIRTUAL`, product `0x0003`) with full `ABS_X/Y/RX/RY` (`-32767..32767`), `ABS_HAT0X/Y`, 18 keys, `SW_TABLET_MODE` (FN switch), and force-feedback rumble (`rumble_a133_driver`).
- **D-Pad ↔ Stick Swap:** Controlled dynamically via `/run/muinput/input_dpad_to_joystick`.

---

## 4. Graphics, Audio & Peripherals

- **Display:** `/dev/fb0` at `1024×768 @ 60 Hz`; color temperature controlled via `/sys/class/disp/disp/attr/color_temperature`.
- **GPU (PowerVR GE8300):** Proprietary GLES2/EGL userspace blobs; `mugl` forwards GLES2 calls across ABI/process boundaries where needed (e.g. 32-bit ports/emulators).
- **Audio:** PipeWire + WirePlumber targeting `alsa_output._sys_devices_platform_soc_sndcodec_sound_card0.playback.0.0`, mixer control `digital volume`, speaker amplifier enable on **GPIO 230**.
- **Wi-Fi / BT:** `xradio_wlan` (`xradio_wlan.ko`, `wlan0`, `nl80211`) + Bluetooth enabled.
- **RGB LEDs:** Supported (`led/rgb = 1`), with a Brick Pro hardware quirk: **Left/Right RGB channels are swapped** compared to other TrimUI models.

---

## 5. How PocketOS Maps to This Architecture

| Layer | muOS Reference | PocketOS Implementation |
| :--- | :--- | :--- |
| **Boot / Kernel / DTB** | `device/tui-brick-pro/package/` | Reuse vendor A133P boot package + Linux 4.9 kernel + `sunxi.dtb` (eMMC disabled by default) |
| **Rootfs & Init** | Buildroot + `script/init/` | Custom Buildroot `br2-external` tree in `os/` with minimal fast BusyBox init |
| **Input Daemon** | `frontend/input/devices/tui-brick-pro/` | `daemons/pocket-inputd` (C/C++): Sunxi GPIO + `/dev/i2c-3` Hall sticks → `uinput` + calibration/deadzones + hotkeys |
| **Power / LED / Audio** | `script/device/{bright,charge,rgb,speaker}.sh` | `daemons/pocket-powerd` (C/C++): AXP2202 PMIC, backlight, sleep/suspend, GPIO 230 amp, RGB LEDs (with L/R swap) |
| **Frontend UI** | `frontend/module/` (SDL2/LVGL) | `frontend/` (native C/C++ SDL2/LVGL/GLES2 UI designed for 1024×768 4:3 + dual sticks) |
| **Emulators** | `device/tui-brick-pro/control/` | `emulators/` (RetroArch + PPSSPP, Mupen64Plus, Dreamcast, PS1, NDS with Brick Pro dual-stick configs) |
