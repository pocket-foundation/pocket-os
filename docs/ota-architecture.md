# PocketOS Boot Chain & A/B Atomic OTA Architecture

PocketOS uses a **dual-slot (A/B) `ext4` rootfs** update system modelled on `BananaLinux`, matched byte-for-byte to the **TrimUI Brick Pro (Allwinner A133P)** BootROM + U-Boot GPT layout. The active running slot is never modified during an update; if power is lost or a download is corrupt, the handheld boots cleanly into the untouched active slot.

## 1. Verified TrimUI Brick Pro SD Partition Layout (`os/board/tui-brick-pro/genimage.cfg`)

Standard GPT at LBA 2 (`entries_lba=2`, **do not** shift `gpt-location` — Allwinner's `sunxi_flash` expects LBA 2, and `boot0.img` at `128K` clears LBA 2–33 cleanly):

| Offset / Partition | Size | Format | Purpose |
| :--- | :--- | :--- | :--- |
| `131072` (`128K`, raw) | 64K | `eGON.BT0` | Stage-1 SPL (`os/board/tui-brick-pro/boot0.img`) — required by A133P BootROM to boot SD |
| `16793600` (`16400K`, raw) | — | `sunxi-package` | Stage-2 `boot_package.fex` (U-Boot, ATF, SCP, DTB) |
| `p1` (`boot`, `37748736`) | 15360K | Android v0 `boot.img` | Brick Pro Linux 4.9 `kernel.bin` (`0x40080000`) + `ramdisk.img` (`0x42000000`) packed by `scripts/mk-sunxi-boot.py` |
| `p2` (`env`, `53477376`) | 1024K | CRC32 U-Boot env | 128 KB CRC32 `env.img` (`boot_normal=sunxi_flash read 45000000 boot; bootm 45000000`, `mmc_root=/dev/mmcblk0p5`) |
| `p3` (`env-redund`, `54525952`) | 1024K | CRC32 U-Boot env | Redundant copy of `env.img` |
| `p4` (`boot-resource`, `55574528`) | 64M | VFAT (`BOOT`) | `kernel.bin`, `sunxi.dtb`, `ramdisk.img`, atomic `pocket-slot` (`a` or `b`), persistent `pocketos-boot.log` |
| `p5` (`rootfs`) | 1G | `ext4` | Active OS rootfs Slot A (`ext4`; the Linux 4.9 vendor kernel also has `squashfs` with `zstd`/`xz`/`lz4`, but the slots use `ext4`) |
| `p6` (`rootfs-b`) | 1G | `ext4` | Standby OS rootfs Slot B for zero-brick A/B OTA |
| `p7` (`POCKETOS_USERDATA`, volume label `POCKETOS`) | ≥128M → Full SD | FAT32 seed → `exFAT` | Persistent user data (`roms/`, `musics/`, `videos/`, `books/`, `saves/`, `updates/`), auto-expanded on first boot. The seed image is built by `scripts/build-image.sh` from `output/images/roms-partition/` and carries the large libretro cores in `/cores` (fbneo, mame2003_plus), which `S06pocket-growroms` keeps across the reformat. OTA never reformats p7, but the `.update.tar` carries the same cores and `pocket-update` moves them into `/cores` once the new system has proved itself (`settle`), so over-the-air updates keep them current. |

## 2. Boot & Init Sequence (`os/board/{common,tui-brick-pro}/rootfs-overlay/etc/init.d/`)

1. **`boot0.img` → `boot_package.fex` → `boot.img` (PocketOS initramfs `/rdinit`, §2.1):** picks slot A (`p5`) or B (`p6`) from `/boot/pocket-slot` and the trial counter, mounts it and runs `switch_root /newroot /sbin/init`. The kernel command line still says `root=/dev/mmcblk0p5`; `/rdinit` ignores it.
2. **`S05pocket-slot`:** Records active slot (`a`/`b`, from the mounted root device) and disk in `/run/pocketos/{slot,disk}`, mounts `p4` at `/boot`, and logs the initramfs log (`/dev/.pocketos/`), `uname`, `/proc/cmdline`, `/dev/fb*`/`/dev/input/*`, and `dmesg` to `/var/log/pocketos-boot.log` (to `/boot/pocketos-boot.log` only on a trial or fallback start: fewer writes beside the slot choice). The slot comes from the initramfs hand-over, else from the mounted root.
- **Slot size (2026-12):** both A/B slots are 1 GiB. The rootfs image stays small (`BR2_TARGET_ROOTFS_EXT2_SIZE`, 352M since 1.0.6, Nintendo DS left 15 MB in 320M (at least 16 MB must stay free, `build-update.sh` checks: ext4 keeps 4096 blocks back even from root, so a fuller image could not make `/boot` on its first start), 288M since PSP came, 2026-12-24) so OTA packages stay small; `S05pocket-slot` grows the mounted ext4 online with `resize2fs` to fill its slot when the filesystem is under 90 % of the partition (log `/var/log/pocketos-resize.log`). `pocket-update apply` refuses an image larger than the target slot (cards flashed with 256M slots need a full reflash once the image outgrows 256M).
3. **`S06pocket-growroms`:** Mounts `p7` at `/mnt/SD1`. On the first boot of a freshly flashed card it relocates the backup GPT header (`sgdisk -e`), expands `p7` to fill the card and formats it as **exFAT** (`mkfs.exfat -L POCKETOS`; GPT name `POCKETOS_USERDATA`). **It formats only what is proven new (2026-12-26):** the partition mounts and holds `.pocketos-seed` (written by `build-image.sh`), or `/boot/pocket-expand` says an earlier format was cut off. No marker, no seed or no mount never means "new". Files already on the new card go through RAM; if they don't fit, it is not formatted. A partition that does not mount after 5 tries is left alone and reported in `/run/pocketos/card-error`: the UI says "this card can't be read" (`shell/first_boot.c`) and skips setup. Tests: `scripts/test-growroms.sh`.
4. **`S10pocket-inputd` & `S20pocket-musicd`:** Start the 250 Hz GPIO + `/dev/i2c-3` Hall-stick `uinput` daemon and silent-start `miniaudio` background music daemon.
5. **`S99pocketos-ui`:** Unblanks `/dev/fb0`, sets LCD backlight (`lcdbl` / `backlight`), and launches `/usr/bin/pocketos-ui` (which auto-detects headless `/dev/fb0` and `mmap`-blits 1024×768 frames while logging output to `/boot/pocketos-boot.log`).

6. **`S99zpocket-bootok`:** only on a trial boot (`/boot/pocket-boot-try` exists): once `pocketos-ui` has kept the same pid for 30 s and its main loop has written that pid to `/run/pocketos/ui-ready` (after 20 s and with the buttons open; a frozen UI never does), and `pocket-inputd` runs, deletes the counter (slot confirmed) and writes `/run/pocketos/boot-ok`.

### 2.1 Initramfs and A/B slot choice (`os/board/tui-brick-pro/initramfs/rdinit`)

`scripts/mk-initramfs.py` builds `ramdisk.img` from this build's own busybox (`output/target/bin/busybox` + `ld-linux-aarch64.so.1`, `libc.so.6`, `libresolv.so.2`, ~1.3 MB gzip) and `rdinit` (`/init` is a symlink). `scripts/build-image.sh` packs it into `boot.img`; `POCKETOS_RAMDISK=vendor ./scripts/build-image.sh` packs the old muOS `ramdisk.img` instead (always slot A). `scripts/test-initramfs.sh` runs the real `rdinit` and busybox under `qemu-aarch64-static` in `unshare -rm chroot` with fake partitions (slot a/b, missing `p6`, corrupt files, counter → fallback, success).

`/rdinit` does what the old muOS `/init` did (mount `proc`/`sysfs`/`devtmpfs`/`devpts`, start `watchdog -t 5 /dev/watchdog0` — the daemon outlives `switch_root` and is the only thing feeding the hardware watchdog — wait for `p5`, move `/proc` `/sys` `/dev`, `switch_root`; it loaded no modules, so neither does ours), plus:

| Step | Behaviour |
| :--- | :--- |
| Wait | `p5` up to 30 s (then carries on), `p4` / `p6` up to 5 s each |
| `p4` | mounted `vfat rw,flush` for the decision only, unmounted before `switch_root` |
| `pocket-slot` | `a` or `b` (whitespace/CRLF ignored). Missing → `a`. Anything else → `a`, file rewritten to `a` |
| `pocket-boot-try` | Exists only while a slot is on trial (`pocket-update apply`/`switch` write `0`, before flipping `pocket-slot`). Each boot adds 1 before `switch_root`. At `3` (or unreadable) the 4th boot takes the other slot, rewrites `pocket-slot`, deletes the counter and writes `pocket-boot-fallback` (`from=b to=a tries=3`) |
| Mount | `mount -o rw <dev> /newroot` (type probed, as before), must contain `/sbin/init`. If the chosen slot fails, the other is tried: a trial slot that fails is given up for good (as above); a confirmed slot is only skipped for this boot. A trial slot without `etc/init.d/S99zpocket-bootok` (older system) gets its counter removed, since it could never confirm itself |
| Errors | No `p4`, unreadable files, failed mounts → slot A. Nothing mounts → keeps retrying `p5` every 2 s (the vendor `/init` also waited forever) |
| Log | `/pocketos-boot.log` on `p4` and `/dev/.pocketos/{initramfs.log,slot}` (devtmpfs survives `switch_root`); `S05pocket-slot` keeps them at the top of the boot log |

A trial slot that hangs restarts by itself: `S05pocket-slot` starts a 5-minute timer on a trial boot and reboots when `/run/pocketos/ui-ready` is missing or its UI does not stay up for 40 s more. After three such boots the old slot comes back. A hang before `S05`, or one that stops the timer too, still needs the power button. A kernel panic stops the watchdog daemon, so the hardware watchdog resets the board (verified 2026-12-26: a new start answered 41 s after the crash); `S00pocket-hw` also sets `kernel.panic` to 10 s. A panic before that depends on the watchdog alone.

**What `apply` guarantees (2026-12-26, each with a test in `scripts/test-update.sh`):** it refuses a target that is mounted and a `/boot` that is not; the first MiB of the slot is blanked first and written last, so a cut-off install can never be started or gone back to; the slot is read back from the card, not from memory, and compared with the signed checksum; a failed switch puts the old choice back and leaves no trial and no `.pending`.

### 2.2 `boot.img` is not updated over the air

`p1` (kernel + initramfs) is shared by both slots, and the vendor U-Boot reads only `boot` (no second copy, no fallback). A bad `p1` write leaves the device unbootable until `p1` is rewritten from a PC, so OTA packages do **not** carry `boot.img` and `pocket-update` never writes `p1` (`kernel.bin` / `sunxi.dtb` in the package are not installed: U-Boot reads only `p1`). A new initramfs reaches devices by flashing the full image, or by hand with `/usr/libexec/pocketos/pocket-bootimg install <boot.img>`: it saves `p1` first (`/mnt/SD1/.pocketos/backup-boot.img`, kept from the first run, plus `prev-boot.img`), writes, drops caches, compares a SHA-256 read back from the card, and rewrites the previous image on mismatch. Procedure and PC recovery: `docs/system-maintenance.md`.

**Boot level.** `BOOT_LEVEL` in `rdinit` numbers the boot partition (handed over as `boot=` in `/dev/.pocketos/slot`; 1 when the line is missing, 0 with a vendor ramdisk). `os/board/<device>/min-boot` is the lowest level a system runs on; it travels in the package (`min-boot`) and the release file (`min_boot`). A handheld below it is told "PocketOS X needs a full install" and refuses the package. Raise both numbers only when an update really depends on a new kernel or initramfs.

## 3. Update Package Format (`scripts/build-update.sh`)

Every image build generates a GitHub Release-ready bundle in `output/images/`:

- `pocketos-tui-brick-pro-<VERSION>.update.tar` containing `rootfs.ext4`, `kernel.bin`, `sunxi.dtb`, `cores/*.so`, `VERSION`, `board`, `min-boot`, `sha256sums` (SHA-256 of every other file) and, when signed, `sha256sums.sig`.
- `SHA256SUMS-tui-brick-pro.txt` (+ `.sig` when signed): for people who download by hand; handhelds use the release file (§3.2).

### 3.1 Release signing (Ed25519, 2026-12-13)

| | Where | Notes |
| :--- | :--- | :--- |
| Private key | `os/secrets/update-signing.key` (gitignored, mode 600; `POCKETOS_UPDATE_KEY` overrides) | Never committed, never in the image. Keep an offline copy |
| Public key | `os/board/common/rootfs-overlay/usr/share/pocketos/update-signing.pub` → `/usr/share/pocketos/update-signing.pub` | PEM SubjectPublicKeyInfo, committed |
| Spare pair | `os/secrets/update-signing-spare.key`, `update-signing-spare.pub` beside the first | `scripts/gen-update-key.sh --spare`. Devices accept either key: if the main one is lost or stolen, sign with the spare (`POCKETOS_UPDATE_KEY=`) an update that carries new public keys. Keep it somewhere else than the main key |
| Signatures | `sha256sums.sig` (in the package), `sig` in the release file | 64-byte raw Ed25519 over the whole file (`openssl pkeyutl -sign -rawin`) |

- **Make the key once:** `scripts/gen-update-key.sh` (OpenSSL 1.1.1+; macOS: `brew install openssl@3`). It refuses to overwrite an existing key (`--force`). Commit the `.pub`, back up the `.key` offline. Losing the key means devices carrying the public key take new packages only after a full reflash or with the developer flag below.
- **Build:** `scripts/build-update.sh` signs both lists when the key exists, using the first openssl that can (`$OPENSSL`, PATH, Homebrew `openssl@3`, Buildroot's `output/host/bin/openssl` in the build container). It stops if the key does not match the committed `.pub` (devices would refuse the package). Without a key it builds unsigned and prints a warning.
- **Device:** only systems whose image carries `update-signing.pub` check signatures; older images (no `.pub`) keep checksum-only behaviour. The image has OpenSSL 3's `libcrypto.so.3` but no `openssl` binary, so `pocket-update` verifies with python3 (in the image) calling libcrypto through `ctypes` (`EVP_PKEY_new_raw_public_key` + `EVP_DigestVerify`); an `openssl` binary with `-rawin` is the fallback (desktop). No new package. `check` trusts the release file only if its signature verifies (§3.2). `apply` verifies `sha256sums.sig` inside the package (so a package copied to the card is checked the same way), then `sha256sum -c`, then refuses any file in the package that `sha256sums` does not list. A missing or bad signature fails with "this update isn't signed by PocketOS" before anything is written; no way to verify at all fails with "can't check the update's signature".
- **Self-built packages (developers):** create `/mnt/SD1/.pocketos/allow-unsigned-updates` (empty file, off by default; e.g. over SSH or the Web Companion's file explorer). Unsigned or self-signed packages then install with a `note:` line on stderr; checksums are still required. Delete the file to turn it off. `pocket-update status` shows `signing=required`, `required (unsigned allowed)` or `off`.
- **Older versions:** `apply` refuses a package older than the running system (going back is `switch`); the developer flag above allows it.

### 3.2 Release files: one per device (2026-12-26)

Releases live in the public repo `pocket-foundation/pocket-os`. A handheld reads only its own file, `stable/<device>.json` on `main` (`raw.githubusercontent.com`, no API limit), so a release for one device never hides or offers anything to another.

```json
{"payload": "<text of the JSON below>", "sig": "<base64 Ed25519 signature of that text>"}
{"format": 1, "device": "tui-brick-pro", "version": "1.2.1", "serial": 1798250000, "url": "https://…/v1.2.1/pocketos-tui-brick-pro-1.2.1.update.tar",
 "size": 312000000, "sha256": "…", "min_boot": 1, "notes": ["…"]}
```

- Text and signature share one file, so a cache cannot serve a new text with an old signature.
- **Compressed package (1.0.3, 2026-12-27):** `"small": {"url": "….update.tar.xz", "size": …, "sha256": "…"}` is the same package through `xz -6` (1.0.2: 116 MB instead of 445 MB). An updater that knows it and has `xz` takes it, a broken entry falls back to the whole package. 1.0.0 to 1.0.2 don't read the key and take the whole one, so **both files are always published**. `apply` looks at the first bytes, not at the name; it asks the file for its unpacked size before it starts. On the Brick Pro: 54 s for the install, 20 s of it unpacking, 9 MB of memory.
- `serial` (time of signing) only grows; a handheld ignores a lower one than it has seen (`updates/.serial`), so an old signed file cannot be replayed.
- **One version number for PocketOS.** A release may carry packages for some devices only; the other devices' files stay as they are.
- **Withdraw:** sign the older package again (`scripts/publish-update.sh --package=<older>`). Handhelds that have not updated stop seeing the newer version and delete their own download of it; those that have updated see "up to date" and can go back by hand.
- `format` lets a later layout tell older updaters to use the full image.


## 4. Device Updater CLI (`/usr/libexec/pocketos/pocket-update`)

| Command | Behavior |
| :--- | :--- |
| `pocket-update status` | Prints `running`, `default`, `version`, `board`, `previous` (the other slot), `previous_version` (from `updates/.slots`, else `.pending`; empty when unknown), `signing`, `slot_a` (`p5`), `slot_b` (`p6`), `trial` (boot-try counter or `none`), `last_fallback` |
| `pocket-update list` | Lists staged `*.update.tar` and `*.update.tar.xz` files in `/mnt/SD1/updates/` |
| `pocket-update check` | Reads the device's release file (§3.2, `POCKET_UPDATE_FEED`), checks signature, device and serial, caches the answer in `updates/.check`: `state`, `latest`, `url`, `size`, `sha`, `blocked=flash` (needs the full image), `checked=<epoch>`, `note=` lines (up to 24), `staged=` or `partial=<bytes>`. Only a strictly newer version is `available`. A failed check prints `state=error` and keeps the last good `.check` |
| `pocket-update download` / `cancel` | Free-space check, resumable `curl -C -` into `updates/.partial` (tied to one version), `progress <bytes> <total>` once a second, compares the SHA-256 from the release file, moves to `updates/`. curl runs at `nice 19`. `cancel` stops curl and the script (pause: `.partial` stays) |
| `pocket-update discard` | `cancel`, then deletes `.partial` (the paused download) |
| `pocket-update apply <pkg>` | `flock`-locked; refused while a trial is unconfirmed (the other slot is the way back), for another or no device name, an older version or a too low boot level. Free-space check, verifies `sha256sums.sig` (§3.1), tar `sha256sums` and that it lists every file, records slot versions in `updates/.slots` (`a=<ver>` / `b=<ver>`; the target is blank while it is written), writes `rootfs.ext4` to the inactive slot (`p5`/`p6`) in 8 MiB chunks with `progress`, verifies byte-for-byte readback `sha256sum`, writes `updates/.pending`, writes `/boot/pocket-boot-try` = `0` then atomically flips `/boot/pocket-slot` (trial boot, §2.1), deletes the installed package |
| `pocket-update settle` | Run by `S99zpocket-bootok` once a boot is good: puts the running slot's large cores in place. `apply` leaves changed cores in `/cores/.slot-<slot>/`; `/cores/.live` names the slot whose cores are in `/cores`. The replaced ones wait in the other slot's folder, so going back brings them back |
| `pocket-update switch [a\|b]` | Same trial start + atomic flip of `/boot/pocket-slot` for instant rollback (removes `updates/.pending`) |

Progress is written atomically to `/run/pocketos/update-download` and `/run/pocketos/update-status`, and printed on stdout as `stage <name>` / `progress <done> <total>` lines that **Settings → system → updates** reads (`frontend/src/domains/settings/settings_update.c`; full flow, guard rails, post-reboot "updated to PocketOS X" / "X didn't start: back on Y, nothing was lost" toast and recovery in `docs/system-maintenance.md`). **Settings → system → go back to the version before** runs `switch`. The script never runs by itself: **when** to check or download (Settings → system → look for updates: never / once a day / once a day + download) is decided by the UI (`settings_update_auto.c`, policy and power cost in `docs/system-maintenance.md`). A package copied to `updates/` on the card installs without Wi-Fi.

> **Slot selection (fixed 2026-12-06, not yet run on hardware):** the muOS ramdisk `/init` always booted `p5`. The PocketOS initramfs (§2.1) reads `pocket-slot` and the trial counter. Devices still running the old `boot.img` keep booting slot A until `p1` is rewritten (full flash or `pocket-bootimg install`).

### 4.1 An update whose screen stays black (2026-12-26)

A successful update asks for nothing (user decision: no "keep this version?" prompt). Three layers instead:

1. **Before release:** `scripts/release-check.sh` asks nine questions about this exact package on a real handheld and keeps the answers in `docs/release-checks/`; `publish-update.sh --push` refuses without them.
2. **Screen check, trial starts only** (`frontend/src/main_screen.c`): from 8 s after the UI's start, once a second: LCD output on, backlight not 0, 32-bit framebuffer, a page that is not one single colour and not see-through. One good look is enough. Eight bad ones by 20 s: no `ui-ready`, restart; the third such start is the last. What can't be read counts as fine, and so does a screen the person switched off. The reason is kept in `/var/lib/pocketos/screen-fault` of that slot.
3. **Silent rescue** (`S07pocket-rescue`): `S99zpocket-bootok` begins a watch when a trial is confirmed (after an install or a "go back" by hand, never after an automatic way back). A start that ends abruptly within 5 minutes is a cut; the second one, not necessarily in a row, runs `pocket-update rescue` at the next start: the other slot on trial, `pocket-boot-fallback`, and an `updates/.pending` that makes the old system say "X didn't start: back on Y". The watch ends after the second power off or restart chosen in the power menu (`/run/pocketos/user-off`), at the next install or switch, or with a rescue. An almost empty battery (10 % or less, no charger) does not count. State: `/var/lib/pocketos/update-watch` in the slot itself, one attempt only.

Not covered: a broken panel, or a setting on the card that both systems share.

## 5. Building, Caching & Flashing

`scripts/build-image.sh` auto-detects **Podman** (rootless with `--userns=keep-id`) or **Docker**, reuses a persistent container (`pocketos-builder-ctr`), forces IPv4 downloads (`wget -4`), and caches downloads (`build/dl`) + compiler output (`build/ccache`):

```bash
# First full ARM64 Buildroot image + OTA package + safe flash to SD card
./scripts/flash-sdcard.sh --build /dev/sdb

# Fast incremental rebuild (PocketOS packages + rootfs + boot/env + genimage + OTA tar) & flash
./scripts/flash-sdcard.sh --fast /dev/sdb

# Build OTA .update.tar + SHA256SUMS (+ .sig when os/secrets/update-signing.key exists) from output/images/
./scripts/build-update.sh
```

## 6. Desktop Smoke Testing (No Hardware Required)

All paths in `pocket-update` can be redirected via environment variables (`POCKET_RUN`, `POCKET_DATA`, `POCKET_BOOT`, `POCKET_SLOT`, `POCKET_SLOT_A`, `POCKET_SLOT_B`, `POCKET_VERSION`, `POCKET_BOOT_ID`, `POCKET_UPDATE_FEED`, `POCKET_PUBKEY` (public key path), `POCKET_LIBCRYPTO` (libcrypto for the ctypes check, e.g. Homebrew's `libcrypto.3.dylib`); macOS has no `flock`, so put a no-op one on `PATH` for `apply`) to test full A/B apply, readback verification, and rollback against regular files in `/tmp/`. `scripts/test-update.sh` does all of this (32 checks: signatures, wrong device, replay, withdrawal, refusals, trial, cores, go back; macOS and Linux). By hand: serve a fake release file and package locally (`python3 -m http.server`) for `check` / `download`; never test against the real feed. Running the script with the image's busybox (`qemu-aarch64-static -L output/target output/target/bin/busybox sh`) catches applet gaps (it has no `stat` and no tar compression).

## What an update keeps (2026-12-27)

An update writes a whole new system into the other slot, so nothing in a slot survives it. Audit of what is written where:

- **On the card, never touched by an update:** settings, Wi-Fi, the login password, favorites, play time, Recents, view choices, covers, trash, reading places, companion sessions (`<SD1>/.pocketos/`), saves, save states, memory cards (`saves/`, `states/`), BIOS files, PortMaster games with their own folders.
- **Copied from the slot before at the first start of a new system** (`S08pocket-carry`): Bluetooth pairings (`/var/lib/bluetooth`), the SSH host key (`/etc/dropbear`). The other slot is empty on a new card: it is mounted with `-t ext4`, never probed (the kernel's exFAT driver crashes on `noload`, and power off then hangs).
- **Not kept, made again:** random seed, start sound volume mirror, update watch.

To check again: on the handheld list the files in the slot that are newer than its start (`find / -xdev -newer <file>`).
