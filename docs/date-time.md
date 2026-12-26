# Date & Time

**Trust:** Live. Code: `frontend/src/core/clock.{c,h}`, `frontend/src/core/clock_tz.c`,
`frontend/src/domains/settings/settings_time*.c`, `frontend/src/shell/clock_prompt.c`,
`os/board/common/rootfs-overlay/usr/libexec/pocketos/pocket-time`,
`os/board/common/rootfs-overlay/etc/init.d/S08pocket-clock`.

## 1. Why this exists

The Brick Pro RTC (`sunxi-rtc`, `/dev/rtc0`) is not battery-backed in practice. After a
power-off, `date` reads 1970. A clock is "not set" when it is earlier than
**2025-01-01 00:00 UTC** (`CLOCK_VALID_EPOCH`). The clock can be set in four ways:

| Source (`/run/pocketos/clock-source`) | Set by |
| :--- | :--- |
| `rtc` | `S08pocket-clock start`: `hwclock -s -u`, if the RTC kept a valid time |
| `saved` | `S08pocket-clock start`: the last saved time in `/mnt/SD1/.pocketos/clock` |
| `ntp` | `pocket-time sync` (wi-fi hooks or **sync now**) |
| `manual` | `pocket-time set` (the date / time editor) |
| `none` | nothing yet |

Cost: there is no daemon, no timer and no polling. Every NTP query is a one-shot
`ntpd -n -q` with a 30 s cap.

## 2. Boot, shutdown, persistence

- `S08pocket-clock start` runs after `S06` has mounted `/mnt/SD1`. If the clock is not
  set, it runs `hwclock -s -u`. If the clock is still not set, or the saved time is
  later, it sets the clock to the saved time. So the clock only moves forward, as far
  as it can tell. The script writes the source file.
- `S08pocket-clock stop` runs before `S06` unmounts the SD card (rcK runs in reverse
  order). It writes the RTC (`hwclock -w -u`) and saves `date +%s` (`pocket-time save`).
  Reboot, power off and the low-battery shutdown all go through busybox init → rcK.
- `pocket-time set` and `pocket-time sync` also save the time when they succeed.
- After a crash or a dead battery, the saved time is old, but it is never earlier
  than the last clean shutdown or the last set/sync.

## 3. `pocket-time`

```
pocket-time set "YYYY-MM-DD HH:MM:SS" | @EPOCH   # system clock + RTC, source=manual
pocket-time sync [--if-auto]                     # ntpd -n -q (<= 30 s), RTC, source=ntp; exit 1 on failure
pocket-time status                               # valid=0|1 source=… auto=0|1 now=<epoch> tz=<posix>
pocket-time mark ntp|manual|rtc|saved|none       # record the source (for hooks)
pocket-time save                                 # write /mnt/SD1/.pocketos/clock
```

`--if-auto` exits 0 and does nothing when `time_auto=0` is in `settings.conf`. The
`CONNECTED` event in `pocket-net-event` and a successful `wifi-connect` in `pocket-net`
both call `pocket-time sync --if-auto &`. The udhcpc hook
`usr/share/udhcpc/default.script.d/50-pocket-ntp` still runs `ntpd` directly. To honour
the toggle and record `source=ntp`, it should call `pocket-time sync --if-auto`.

## 4. Time zone

The image has no tzdata: the defconfig does not set `BR2_TARGET_TZ_INFO`, so there is
no `/usr/share/zoneinfo`. glibc reads POSIX `TZ` strings without it, so PocketOS uses
POSIX `TZ` strings:

- `core/clock_tz.c` has 33 curated zones (UTC, the Americas, Europe, Africa, Asia
  including Jakarta WIB / Bali-Makassar WITA / Jayapura WIT, Singapore, Shanghai,
  Tokyo, Kolkata, and Australia / NZ), each with its DST rule. `settings.conf` stores
  the **index** (`time_zone=`, default 0 = UTC). The table is append-only.
- The UI calls `setenv("TZ")` + `tzset()` at start (`clock_init()` in `shell_create`)
  and on every change. Child processes (RetroArch, ports, `pocket-time`) inherit it.
- On change, the UI also writes the POSIX string to `/mnt/SD1/.pocketos/TZ`.
  `/etc/profile.d/pocket-tz.sh` (login and SSH shells) and `pocket-time` read it. The RTC
  always holds UTC.

## 5. Settings → date & time

Names of 2026-12-24. The line under the list explains the focused row and says what is true now.

| Row | Kind | Behaviour |
| :--- | :--- | :--- |
| set by itself over wi-fi | toggle (`time_auto`, default on) | Help: `synced over wi-fi` (source ntp), `syncing…`, `waiting for wi-fi` (not set, no wi-fi), `syncs when wi-fi connects`, `connected · not synced yet`, `off · set by hand`. Switching it on while connected runs one sync |
| set it now | action | One `pocket-time sync` in a worker thread. Toasts `clock synced` / `couldn't reach a time server`. Without wi-fi: `connect to wi-fi first` |
| date and time | action → editor | First year / month / day (a weekday preview helps catch a wrong day), then hour / minute (12 h display when the clock is `2:05 pm`) |
| time zone | action → list | 7 visible rows. The current zone has an accent marker |
| clock | `14:05` (default) · `2:05 pm` (`time_24h` 1 / 0) | Top bar, Control Center and settings rows |

In the editor, Up/Down change the focused field (the main loop's hold-to-repeat
applies), Left/Right move between fields, A saves and B cancels. Saving calls
`pocket-time set @<epoch>` in a worker thread and turns **set by itself** off.
Saving the date always opens the time next. An unset clock starts the editor at the build date, 12:00.

## 6. Unset clock in the UI

- Top bar: `--:--`. Control Center header: `date not set`. Home status line: `date not set`.
- Settings rows: `not set`.

## 7. First-boot prompt (`shell/clock_prompt.c`)

The prompt is a Keybed panel over Home with three keys: **connect to wi-fi** (only when
`pocket-net` is present; opens settings → connections → wi-fi), **set manually** (opens the
date editor, then the time editor), and **later** (B; shows a toast that points to
settings).

- The prompt is considered only while the clock is not set.
- It waits for a short grace period after the UI starts. The grace is 6 s, or 25 s if
  the wi-fi link is already up, so that a boot-time NTP sync can finish first. It shows
  only over a quiet Home: no Control Center, no modal, no boot hand-over, no restart
  screen.
- It shows at most once per boot. `/run/pocketos/clock-prompted` (tmpfs) also covers UI
  restarts after a port hand-off or a crash.
- On the boot that shows the first-boot setup wizard (`docs/system-maintenance.md`) the
  prompt is skipped: the wizard has its own date & time step (`clock_prompt_skip()`).
  Later boots with an unset clock get the prompt as before.
- It closes by itself, with the toast `clock set automatically`, when the clock becomes
  valid while the prompt is open. If the clock becomes valid first, the prompt never
  shows.
- Idle cost: the check runs on every rendered frame. The prompt is not a "busy" overlay,
  so an idle Home with the prompt open still wakes only once per second
  (`SDL_WaitEventTimeout(1000)` in `main.c`), and it adds no timer.

## 8. Desktop and snapshots

The UI changes the real clock only on the handheld, outside snapshot mode
(`sys_hw_is_handheld() && !dev_snapshot_active()`). Elsewhere it simulates the clock:

- `POCKETOS_FAKE_CLOCK=<epoch>` starts the simulated clock. `0` = not set, which shows
  the prompt.
- Setting the date or time moves only the simulation. **sync now** shows the toast
  `sync works on the handheld only`.
- In snapshot mode the UI does not write the `TZ` file, and the prompt has no grace
  period.

```
POCKETOS_FAKE_CLOCK=0 POCKET_NET_FAKE=idle scripts/snapshot-ui.sh /tmp/prompt.png "wait,wait" 1
```
