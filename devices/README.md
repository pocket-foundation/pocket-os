# Devices

One repo, three layers. A handheld is described here, not in the code.

| Layer | Where | Holds |
| :--- | :--- | :--- |
| Shared | `frontend/src/{core,shell,domains}`, `daemons/`, `os/package/`, `os/board/common/`, `os/configs/common.config` | Everything that is the same on every handheld |
| Chip | `frontend/src/platform/<SOC_FAMILY>/`, `frontend/src/platform/<SOC>/`, `os/configs/soc-<SOC>.config` | How a chip family or a chip does it: display driver, backlight, framebuffer, sound codec, CPU and kernel settings |
| Device | `devices/<device>/device.conf`, `daemons/pocket-inputd/boards/<device>.c`, `os/board/<device>/`, `os/configs/device-<device>.config` | Facts: name, screen, kernel paths, stick addresses, button pins, boot files, lights |

| Device | Folder | Chip | Screen | State |
| :--- | :--- | :--- | :--- | :--- |
| TrimUI Brick Pro | `tui-brick-pro` | A133P | 1024 × 768 | supported |
| Anbernic RG40XX H | `rg40xx-h` | H700 | 640 × 480 | planned |
| Anbernic RG34XXSP | `rg34xx-sp` | H700 | 720 × 480 | planned |

## Building for one

`DEVICE` is the folder name, `tui-brick-pro` when not given.

- Image: `scripts/build-image.sh --device=<device>`. Update package, push and flash: `DEVICE=<device> scripts/build-update.sh` (`push-dev.sh`, `flash-sdcard.sh`).
- The UI on a computer: `make -C frontend DEVICE=<device>`.
- The Brick Pro builds into `output/`, any other device into `output-<device>/` (on macOS make that a link into the case-sensitive image first, like `output/`: `docs/handoff.md`).
- A device with `STATUS=planned` is refused by the scripts.

An update package is named after its device and carries that name inside; a handheld refuses one made for another device (`pocket-update`, `/etc/pocketos/board`).

## Rules

- `device.conf` is the only place for a fact about a handheld. `device.mk` turns each `KEY=value` into `DEV_KEY` in a generated `device.h`; the scripts read the same file.
- Shared code never asks which device it is. It uses a `DEV_*` value, or calls `platform/platform.h`. `scripts/check-architecture.sh` fails on hardware paths and device names in the shared UI code.
- `platform/` may include `core/`, never `domains/` or `shell/`.
- In `os/board/`, a file goes in `common/` unless it differs per device. A device's file replaces the common one with the same path.

## Adding a device

1. `devices/<device>/device.conf`: copy the Brick Pro's, fill in what you measured on the real device. Leave a key out when the device has no such part.
2. `daemons/pocket-inputd/boards/<device>.c`: its buttons.
3. A new chip: `frontend/src/platform/<SOC>/` with the calls of `platform.h` its family does not have yet, and `os/configs/soc-<SOC>.config`.
4. `os/configs/device-<device>.config` and `os/board/<device>/`: `genimage.cfg`, boot files, `initramfs/`, and in `rootfs-overlay/` its own `etc/pocketos/board`, `etc/board`, sound start-up and lights.
5. Set `STATUS=supported` when it boots.

## Not split yet

- The UI is laid out for 1024 × 768: many screens still hold positions for that size, so 640 × 480 and 720 × 480 need their own layout work.
- `pocket-usbnet` and `pocket-netfs` (Rust) and some shared scripts (`pocket-net`, `pocket-bt-audio`, `S02pocket-boot`, `S99pocketos-ui`) still name Brick Pro parts: battery and Wi-Fi driver, amplifier pin, backlight file. They need a value from the device before a second one can use them.
- The boot loader files, the kernel and the partition table are the Brick Pro's.
