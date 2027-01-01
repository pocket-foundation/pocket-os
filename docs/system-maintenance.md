# System maintenance: updates, storage, backup, reset, first boot, recovery

Settings → **system** (the last category) holds the rows below (names of 2026-12-24). Each opens a modal panel over the settings pane (`frontend/src/domains/settings/settings_sys.h`).
REQ §5.11, §5.12, §23, §28.1.

| Row | Panel | Helper |
| :--- | :--- | :--- |
| updates | check → notes → download (pause / resume) → install and restart; package from the card | `pocket-update` |
| look for updates | never / once a day (default) / once a day + download | none (policy in the UI) |
| storage | card usage and space per category (C worker thread) | none |
| backup and restore | back up settings and saves, restore one | `pocket-backup create / restore` |
| go back to the version before | switch to the other A/B slot, explained | `pocket-update switch` |
| reset settings | hold A 2 s, "erase everything" advice | `pocket-backup reset` |
| about | version, device, build date, slot, card, licences (the shipped NOTICE) | none |

Cost rules (Cortex-A53, battery): nothing polls. A helper runs on a worker
thread that blocks in `read()` on its stdout (`settings_job.c`) and wakes the
main loop once per output line; the helpers print progress once a second. The
storage walk runs only when the panel opens without a result or on Y. While a
download, install, backup, restore or reset runs, `main_idle.c` holds the
screen on (`settings_sys_busy()` → `idle_inhibit`).

## Helper output protocol

Both helpers print machine lines on stdout; the UI merges stderr into the same pipe.

| Line | Meaning |
| :--- | :--- |
| `stage <name>` | a new step started (resets progress) |
| `progress <done> <total>` | bytes (download, slot write) or files (backup, restore) |
| `ready <path>` / `done <ver> (slot x)` / `ok <text>` | finished successfully |
| `pocket-update: <reason>` / `pocket-backup: <reason>` (stderr) | failure, short lowercase text shown as is; exit 1 |

The UI starts each helper with `posix_spawn` in its own process group; cancel is
`SIGTERM` to the group (curl / tar / gzip stop too). `pocket-backup` removes its
partial archive on `TERM`; `pocket-update download` keeps `updates/.partial`
for resume. Closing the UI (port hand-off, restart) cancels a running helper
(`settings_sys_shutdown()` from `shell_destroy`).

## Updates

Files: `settings_update.c` (states, keys, jobs), `settings_update_draw.c` (panel),
`settings_update_auto.c` (cache, policy, marks, after-restart result),
`settings_update_fake.c` (snapshots), `settings_upd_priv.h`.

### Panel states (Settings → system → updates)

One headline, one sentence, at most one note card, then a scrolling card or a
progress bar, then the keys. Left/Right picks a key, Up/Down scrolls the card,
A presses, B leaves (never during an install).

| State | Shows | Keys |
| :--- | :--- | :--- |
| never checked | installed version, what automatic updates is set to | check for updates |
| checking | "this takes a few seconds" | (B leaves, the check goes on) |
| up to date | "checked today at 14:05" / "yesterday" / "n days ago" | check again |
| available | size, "what's new" (up to 24 notes, wrapped, scrolls) | download · later |
| later | "when should PocketOS remind you?" | tomorrow · next week · skip this version (B goes back) |
| needs a full install | the update changes the kernel or startup files; back up and flash the image | close · skip this version |
| downloading | bytes and percent; "you can keep playing" | pause |
| paused | bytes kept on the card, bar | resume · later · delete download |
| checking the download | SHA-256 | none |
| ready to install | "before you install" (4 facts) + what's new | install and restart · later |
| on the card | file name and size of a copied package | install and restart · check online |
| installing | one bar over the five `apply` steps, red "don't turn off" | none, B is ignored |
| error | reason from the helper; what was kept | try again · close |
| no wi-fi | how to connect or install from the card | wi-fi settings · close |

Note card, one at a time: what blocks the next step (battery under 30 % without
the charger, not enough card space, no wi-fi), else "PocketOS X could not
start, so the handheld went back to Y by itself. nothing was lost" after a
failed trial boot, else "updated from X to Y" after a good one (from
`updates/.last`).

"later" asks when to be reminded: no dot, toast or automatic download for that
version until then, then the toast once more. Without a set clock the reminder
comes at the next start. "skip this version" does the same for good; the panel
still offers it. A newer version ends both. "pause" holds until the user resumes (the policy never resumes a download
the user paused).

### Automatic updates (Settings → system → look for updates)

`settings.conf` key `auto_update`: `0` off, `1` check only (default), `2` check
+ download. Owner: `settings_update_auto.c`, called every frame from
`main_idle.c` (`settings_update_auto()`); it returns at once while a game runs
and otherwise compares one tick count. At most once a minute, and only while
frames are drawn anyway, it looks at the conditions:

| | Condition |
| :--- | :--- |
| check | last good check ≥ 24 h ago (no clock: once per boot); wi-fi **already connected** (never turned on, no scan); no game running; screen on, or charger in; battery ≥ 20 % or charging; no other helper running; updates panel closed |
| failed check | silent, next try after 6 h awake |
| download (mode 2) | all of the above, the charger is in, the version is not skipped, not paused by the user and did not fail to start before; guard rails below |
| download stops | the charger comes out or the mode changes (within a minute), a game starts (at once); `.partial` is kept and it resumes when the conditions return |

Cost: one HTTPS GET of the device's release file (about 1 kB, a moment of radio
and CPU) a day. A background download does not hold the screen on
(`settings_sys_busy()` leaves it out) but keeps Wi-Fi out of power save
(`settings_update_background()`); a download the user started holds the screen
on as before. curl runs at `nice 19`. Installing is never automatic.

Result of a check: `updates/.check` (see below). A new version raises one toast
per version ("PocketOS X is available · settings › system", through the
notification filter, so do not disturb keeps it quiet) and `SYS_NOTICE_UPDATE`
(`core/sys_notice.h`): a dot on Home's settings tile, on the system category
and after the "updates" label, and the row value says "X available". Off the
handheld the policy only runs with an explicit `POCKET_UPDATE_FEED`.

### Helper and files

`pocket-update check` reads `stable/<device>.json` of the release repo (signed;
`docs/ota-architecture.md` §3.2) → `state=available` with `latest`, `size`, `url`,
`sha`, `checked=<epoch>`, `partial=<bytes>` or `staged=<path>`, `blocked=flash` and
up to 24 `note=` lines. Only a strictly newer version (dotted numeric compare)
counts. A failed check prints `state=error` and leaves
the last good `updates/.check` in place. The UI reads the file, not the pipe,
and decides the state itself: a package for `latest` on the card = ready,
`.partial` for it = paused.

| File in `<card>/updates/` | Writer | Holds |
| :--- | :--- | :--- |
| `.check` | helper | last good answer |
| `.partial`, `.partial.ver` | helper | paused download and its version (`pocket-update discard` removes them) |
| `.seen` | UI | `notified`, `skipped`, `held`, `snoozed` versions, `snooze_until` |
| `.serial` | helper | highest release-file serial seen (older copies are ignored) |
| `.fetched` | helper | name of the package it downloaded itself: deleted when that version is withdrawn or replaced |
| `.pending` | helper | versions, slots, boot id of an install waiting for its restart |
| `.last` | UI | `result=ok\|failed`, `version`, `from`, `when` of the last install |
| `.slots` | helper | `a=<version>`, `b=<version>`: what each slot holds (blank = unknown or half written) |
| `*.update.tar`, `*.update.tar.xz` | helper / user | finished download, or a package copied by hand |

**Install without Wi-Fi:** copy `pocketos-<board>-<version>.update.tar` into
`updates/` on the card (card reader, or the Web Companion's file explorer:
card → updates → upload). The panel finds it when it opens ("PocketOS X is on
the card"). `apply` checks the board and every checksum before it writes.

Guard rails, checked by the UI before it starts the helper and shown in the
note card before the user presses anything:

| Step | Battery | Free card space | Wi-Fi |
| :--- | :--- | :--- | :--- |
| download | ≥ 30 % or charger | 2 × package + 64 MB (download + unpack) | connected |
| install | ≥ 30 % or charger | package + 32 MB (unpack) | — |

`pocket-update download` repeats the space check, ties `.partial` to the version
(a newer release starts over), resumes with `curl -C -` (restarts once if the
server ignores ranges), then compares the SHA-256 from the signed
release file. `apply` checks `sha256sums.sig` inside the package, so a package
copied to the card is checked the same way. A missing or
bad signature stops with "this update isn't signed by PocketOS" before anything
is written. Keys, build and verify: `docs/ota-architecture.md` §3.1.

**Installing a self-built package (developers):** create an empty file
`.pocketos/allow-unsigned-updates` on the card (SSH, card reader or the Web
Companion's file explorer), copy the package into `updates/`, install it from
the panel, then delete the flag. Off by default; checksums are still checked.

`pocket-update apply` writes the slot in 8 MiB chunks with progress, verifies
the read-back SHA-256, records the version in each slot in `updates/.slots`
(`a=1.4.0` / `b=1.5.0`), stages changed cores, writes `updates/.pending`, flips
`/boot/pocket-slot`, deletes the installed package and prints `done`. The UI
then shows the "restarting…" screen and reboots (`shell_restart`).

After the restart `shell/first_boot.c` calls `settings_sys_boot_result()`: a
`boot_id` different from the current one means the handheld restarted; if the
running version equals `to_version` the toast is "updated to PocketOS X",
otherwise "X didn't start: back on Y, nothing was lost" (the initramfs went back
after three tries; a calm one-liner because a toast holds about 60 characters,
and the updates panel's note card says it in full: "the update to X didn't
start, so PocketOS went back to Y by itself. nothing was lost."). The
outcome goes to `updates/.last`, `.pending` is removed. `pocket-update switch`
removes `.pending` too (a manual switch is not an update result).

**Previous system** (its own row, and in reset): the row shows the version in
the other slot ("1.4.0"; "1.5.0 next start" while a switch or an install waits
for the restart), and the page says "previous system: PocketOS 1.4.0 · slot b".
The version comes from `updates/.slots` (written by `apply`; `pocket-update
status` prints it as `previous_version`), else from `updates/.last` on a
handheld updated before `.slots` existed; unknown → "slot b". When the other
slot holds no system (a card that never took an update; ext4 / squashfs magic
read once) the row says "none yet" and the page explains instead of offering a
switch.

Desktop and test overrides: `POCKET_RUN`, `POCKET_DATA`, `POCKET_BOOT`,
`POCKET_SLOT`, `POCKET_SLOT_A/B`, `POCKET_VERSION`, `POCKET_BOARD`,
`POCKET_UPDATE_FEED`, `POCKET_BOOT_ID`, `POCKET_PUBKEY`, `POCKET_LIBCRYPTO`
(script), `POCKETOS_BOOT_ID` (UI),
`POCKET_LIBEXEC` (UI: helper directory). Never point a test at the real feed:
serve a fake release JSON + package with `python3 -m http.server` (or a
throttled server to watch progress) and set `POCKET_UPDATE_FEED`. Snapshots:
`POCKET_UPDATE_FAKE=<state>[,<extra>]` (states `idle checking uptodate
available skipped downloading verifying paused ready local installing
error-check error-download error-install nowifi flash`; extras `remind rolledback updated
nospace long noprev`), with `POCKETOS_FAKE_BATTERY=18` for the battery guard
and `POCKET_NET_FAKE=off` for the wi-fi guard.

## Storage

`statvfs` on the card root for total / used / free (the settings row shows
"x free", refreshed on screen entry). A worker thread sums `st_blocks` under
`roms`+`bios` (games), `musics`/`music`, `videos`, `books`, `photos`,
`saves`+`states`, `screenshots`; "other" is used minus those. The result and
its time are kept in memory and in `<prefs dir>/storage.cache` (not in snapshot
mode); X measures again (Y is options, D1 2026-12-13). The running slot's usage comes from `statvfs("/")`
on the handheld. The card is internal, so there is no eject. Low space: one
toast per boot when free < 500 MB, 1.5 s after boot (5 s after an update
result toast) and after a finished download or backup.

## Backup & restore

A running backup goes on when its page is left. Power off, restart and a
PortMaster game (it ends the UI) would stop it, so they ask first:
`shell_ask_backup()` in `shell/power_menu.c`, `scripts/test-backup-ask.sh`.
The critical battery power-off never asks.

`pocket-backup create` writes `<card>/backups/pocketos-backup-YYYYMMDD-HHMMSS.tar.gz`
(tar piped through gzip: the image's busybox tar has no compression) holding:

- `.pocketos/` (settings, controls, playlists, reading positions, video
  positions, recent activity, `backup-info`), without caches (`thumbs/`,
  `music-art/`, `logs/`, `*.cache` = `music_tags.cache`, `bios-md5.cache`,
  `storage.cache`, reader `*.meta` / `*.cov`), without the trash and without
  secrets or device state (`wpa_supplicant.conf`, `wifi/`, `clock`, and what
  `SECRET` in the script lists: SSH password, keys and switches, paired browsers);
- `saves/` and `states/`.

Games, BIOS, music, videos, books, photos and screenshots are never included.
Progress counts files. `restore <file>` checks gzip integrity, requires
`.pocketos/backup-info`, refuses any path outside `.pocketos/`, `saves/`,
`states/` or with `..`, skips `SECRET` and the trash (backups up to 1.0.0 hold
them; the trash list of then would hide what was deleted since), extracts with `-o` (exFAT has no owners), sends
`SIGHUP` to pocket-inputd and the UI restarts the handheld. The restore
confirmation's default focus is cancel.

## Reset

"reset settings" lists what goes (settings, sounds, button mapping,
stick calibration, hotkeys, time zone, wi-fi networks, paired browsers, setup
flag) and what stays (games, saves, states, music, playlists, videos, photos,
books and reading progress, screenshots, backups). The red key needs A held
for 2 s (`core/hold.h`: any button release ends the hold). `pocket-backup reset`
first saves the settings it removes into `backups/pocketos-before-reset-<stamp>.tar.gz`
(restorable from the list, without Wi-Fi and secrets), stops the companion (it would write
its paired browsers again), then deletes `RESET_FILES` and `RESET_SECRET` of the script
under `.pocketos`, and the handheld restarts into the setup
wizard. After a reset or a restored backup `prefs_let_go()` stops the UI from
saving its old settings over the result before the restart. Erasing the card is not offered; the panel explains how to delete the
folders from a computer.

## First-boot setup wizard (REQ §28.1)

Shown once, from `shell/first_boot.c`, when `<prefs dir>/setup-done` is
missing and the card is writable; turned off half way, it comes back. Steps:
welcome → look (Console UI, chosen beforehand, or Classic UI; the page turns into the one in focus,
and each brings its wallpaper: `docs/ux/lock-wallpaper.md`; `scripts/test-setup.sh`) → wi-fi (opens the normal wi-fi
panel) → date & time (zone list, date and time editors, 24-hour) → buttons
(which button confirms in PocketOS: `swap_ab` in `settings.conf`, games never see it) → done ("start using
PocketOS" writes the flag and goes Home). Y skips the whole setup on welcome
and skips the wi-fi and date & time steps; the other steps already have a choice
made, so they only offer A / B. Skipping everything leaves Console UI. B goes back. One progress cue: `step 3 of 6`
(no dots). English only for now. On that boot the wizard replaces
the clock prompt (`clock_prompt_skip()`); later boots with an unset clock still
get the prompt. Snapshot mode never writes the flag; `POCKETOS_SETUP=1` forces
the wizard in snapshots.

## Recovery when the UI cannot start

What exists today (no invented boot features):

- **From a computer:** the BOOT partition (p4, VFAT) holds `pocket-slot`
  (`a` or `b`). Editing it changes the slot `S05pocket-slot` records, and
  `pocket-update switch` from SSH does the same.
- **Reset settings from a computer:** delete `/.pocketos/settings.conf` (or the
  whole `.pocketos` folder) on the ROMS partition; saves and games stay. A
  broken button mapping: delete `.pocketos/buttons.conf`.
- **SSH** (if it was on): `pocket-update switch`, `pocket-backup restore <file>`.
- There is no button-at-boot recovery or safe mode: the vendor U-Boot has no
  such hook, and the initramfs only does the automatic A/B fallback below.

**Automatic fallback (initramfs, 2026-12-06):** an update or `switch` puts the
new slot on trial (`/boot/pocket-boot-try`). If the UI has not run for 30 s
after three boots, the fourth boot returns to the other slot and writes
`/boot/pocket-boot-fallback`; the UI then reports "X didn't start: back on Y, nothing was lost".
From a computer: write `a` or `b` to `pocket-slot` on the BOOT partition and
delete `pocket-boot-try`. Details: `docs/ota-architecture.md` §2.1. Devices
whose `p1` still holds the muOS ramdisk always boot slot A.

## Installing a new boot.img (kernel + initramfs) by hand

`p1` is shared by both slots and has no backup copy in U-Boot: a bad write
means the device does not boot until `p1` is rewritten from a PC. OTA never
writes it. To install a `boot.img` built by `scripts/build-image.sh` on a
running device (SSH on, battery charged, ROMS card mounted at `/mnt/SD1`):

```sh
# host: copy the image and the tool (the tool ships in images built after 2026-12-06)
scp output/images/boot.img root@<ip>:/mnt/SD1/.pocketos/new-boot.img
scp os/board/common/rootfs-overlay/usr/libexec/pocketos/pocket-bootimg root@<ip>:/mnt/SD1/.pocketos/
# device: saves p1 to /mnt/SD1/.pocketos/backup-boot.img (first run only) and
# prev-boot.img, writes, reads back (SHA-256 after dropping caches), restores
# prev-boot.img on mismatch
ssh root@<ip> 'sh /mnt/SD1/.pocketos/pocket-bootimg install /mnt/SD1/.pocketos/new-boot.img && sync'
# host: keep a copy of the original p1
scp root@<ip>:/mnt/SD1/.pocketos/backup-boot.img ./backup-boot-$(date +%F).img
```

Check before rebooting: `sh /mnt/SD1/.pocketos/pocket-bootimg verify /mnt/SD1/.pocketos/new-boot.img`
prints `match`. After the reboot: `cat /dev/.pocketos/initramfs.log
/dev/.pocketos/slot` shows the initramfs decision (a rootfs with the new
`S05pocket-slot` also puts it at the top of `/boot/pocketos-boot.log`), and
`pidof watchdog` still finds the watchdog daemon.

Rollback on the device (it booted but misbehaves):
`sh /mnt/SD1/.pocketos/pocket-bootimg rollback` (writes `backup-boot.img`), or
`... rollback /mnt/SD1/.pocketos/prev-boot.img`, then `sync; reboot`.

Recovery from a PC (device does not boot): put the card in a reader, find it
with `lsblk` (say `/dev/sdX`; partition 1 is `boot`, 15 MiB), then

```sh
sudo dd if=backup-boot-<date>.img of=/dev/sdX1 bs=1M conv=fsync
sudo cmp -n "$(stat -c %s backup-boot-<date>.img)" backup-boot-<date>.img /dev/sdX1 && echo ok
```

On macOS find it with `diskutil list physical` (the built-in SD reader shows as internal) (say `/dev/disk4`), then
`diskutil unmountDisk /dev/disk4`, write to `/dev/rdisk4s1` with the same `dd`
line, and compare with `stat -f %z` in place of `stat -c %s`.

The backup on the card is at `.pocketos/backup-boot.img` on the ROMS partition
(p7), if the host copy is missing. Without any backup, write a `boot.img` built
with `POCKETOS_RAMDISK=vendor ./scripts/build-image.sh` (the muOS ramdisk,
always slot A), or reflash the whole card with `scripts/flash-sdcard.sh`.

## Unverified

- On hardware: none of this has run on a Brick Pro yet (download over real
  Wi-Fi, `df` on exFAT, slot write speed, reboot, restore on exFAT).
- The PocketOS initramfs has only run in a qemu-user chroot with fake
  partitions (`scripts/test-initramfs.sh`): not yet on a Brick Pro (real vfat /
  ext4 mounts, devtmpfs, watchdog, `switch_root`, `pocket-bootimg` on `p1`).
- Release signing (2026-12-13) is tested on the desktop only (fake feed: good, missing, other-key, tampered list, unlisted file, allow-unsigned, no key, no verifier). The ctypes check against the image's `libcrypto.so.3` and python 3.11 has not run on the handheld yet, and no release key exists until `scripts/gen-update-key.sh` is run.
- Low-space toast: logic only, not seen (needs a nearly full card).
- Automatic updates: the policy has not run on a Brick Pro (cost of the daily
  check, a background download next to a game's SD writes, charger unplug).
