# Screen Timeout — auto screen off when idle

**Status:** implemented (`core/idle.{h,c}`, `src/main_idle.c`, settings row `KIND_SCREEN_OFF`). Not yet wired: OTA apply (no in-UI apply flow), photo viewer (none yet), `idle_poke()` from the libretro pad poll (SDL button events already reset the clock). **Scope:** one setting, one idle clock, backlight off/on.
**Supersedes:** the `Display Timeout` row in [Ch. 3](./03-system-flows-and-states.md) Category 2 (values, default and location change here).
**Requirement:** this is the automatic entry into *Display Off / Audio-only* (Requirements v1.3 §5.4). Lock Screen and Pocket Protection are out of scope.

User request: *"a setting to turn off the screen when there is no user input, default 30 s"*.

**No auto sleep (user decision 2026-12-26):** the handheld never suspends by itself. At rest it is dark and locked, and wakes at once. Suspend is a key of the power dialog (hold `Power` › `sleep`). The setting `then sleeps after` (`auto_sleep`) is gone; an old line in `settings.conf` is ignored.

## 1. Decisions at a glance

| Question | Decision | Why |
| :--- | :--- | :--- |
| Where | settings > battery & sleep, first row | It saves battery; people look for it next to "sleep". |
| Default | 30 seconds | As requested; the screen is the largest battery drain. |
| Warning | Backlight dims for the last 5 s | A warning with no text to read; works over games and video. |
| Off means | Backlight off, rendering paused, everything else runs | Music, downloads, Web Companion and updates must not stop. |
| Full sleep later | Never by itself (2026-12-26). Hold `Power` › `sleep`. | Waking must feel like a phone; music and downloads must not stop. |
| Wake | Any button; the press is swallowed | A press made blind must never do something the user cannot see. |
| Video playing | Never turns off | Watching is not idle. |
| Game, reader | Use at least 5 min; a game is paused before the screen goes off | Cutscenes and reading have long gaps, but a forgotten game must not drain the battery. |

## 2. The setting

First row of `battery & sleep`.

| Part | Copy |
| :--- | :--- |
| Label | `screen goes off after` |
| Values | `15 seconds` · `30 seconds` (default) · `1 minute` · `2 minutes` · `5 minutes` · `never` |
| Help | `when you press nothing. music keeps playing. to sleep, hold power.` |
| Choice `never` | `until you press power. uses more battery` |

- **Control type:** choice. `Left`/`Right` change the value (no wrap), `A` lists all values. It applies and is saved at once.
- No Control Center tile and no first-run question. One place only.

## 3. Sequence

`T` is the chosen time. All times count from the last input.

| Phase | When | What happens |
| :--- | :--- | :--- |
| **on** | 0 … `T − 5 s` | Normal. |
| **dim** | `T − 5 s` … `T` | Backlight fades over 600 ms to 20 % of the user's brightness (phone-like, 2026-12-12; was 300 ms / 40 %). Backlight only: no scrim, no text, no toast. |
| **off** | `T` | A running game is paused first (pause drawer opens; its audio device is closed). Backlight off, then `fb0/blank` = 4 (fb layer off) after the last dark frame (the lock screen) is blitted; after 2 min off the LCD output (display engine, DSI, panel) is switched off too (its 60 Hz vsync irq kept the CPUs out of cluster sleep). At the wake edge the output comes back first (~0.9 s panel init, only after 2 min+ off), then the unblank (backlight held at 0), before the wake frame is drawn. `shell_render` and the fb blit are skipped; the main loop sleeps in `poll()` on the pad, power key and headphone jack with a 2 s tick (1.5 s while music plays, 100 ms with a "keep audio" video or a covers job): a button or volume key still answers at once. |

**Keeps running while off:** music (`pocket-musicd`), track changes, sleep-relevant polling (battery, `media_session_sync`), Wi-Fi, Web Companion uploads/downloads, OTA download, the low-battery shutdown policy.
**Stops while off:** drawing, animations, the Now Playing visualiser, game emulation (paused).

`never` disables dim and off. The power key still works.

## 4. Wake

| Input, screen **off** | Result |
| :--- | :--- |
| A/B/X/Y, D-pad, L1/R1/L2/R2, L3/R3, START, SELECT, MENU, FN1/FN2 | Wake. Press is swallowed. |
| Power, short press | Wake. Press is swallowed (it does **not** suspend). A second short press turns the screen off again. |
| Power, long press | The power dialog. |
| Vol + / Vol − | Volume changes. Screen stays off (Requirements §5.4: media keys work without waking). |
| Sticks, FN slide switch, headphone plug, charger plug | Nothing. These move in a pocket. |

- **Swallow rule:** the waking press never reaches the shell, a screen or a game. Ignore its key-down, auto-repeats and key-up; accept input again once that button is released (or after 250 ms, whichever is later).
- **Restore:** backlight fades up to the user's brightness over 150 ms. The first frame is rendered before the fade starts so the user never sees a stale picture.
- **Press during dim:** restores brightness (150 ms) and is also swallowed. Rule for users: *a press that brings the light back does nothing else.* Exception: a running game reads the pad directly, so the press reaches the game; that is correct, the player is playing.
- **After full sleep:** resume as today (power key), screen on at full user brightness, idle clock restarted.

## 5. What counts as activity, and exceptions

**Resets the clock (screen on):** every button and D-pad press, Vol + / Vol −, brightness keys, power key, MENU, a stick pushed past 50 %, and game pad input read by the libretro core.
**Does not reset:** toasts, track changes, headphone or charger plug, Web Companion activity, battery warnings.

| Situation | Class | Behaviour |
| :--- | :--- | :--- |
| Video playing, windowed or fullscreen | **block** | Never dims. Paused or ended video: normal. |
| OTA apply in progress ("do not power off") | **block** | Never dims. |
| Boot splash, first-run flow | **block** | Never dims. |
| File copy/move/delete with a progress dialog | **block** | Never dims until the dialog closes. |
| Game running, not paused | **long** | Uses `max(T, 5 min)`. Game is paused before off. |
| Game paused (pause drawer open) | normal | Uses `T`. |
| Reader with a book open, photo viewer | **long** | Uses `max(T, 5 min)`. |
| Web Companion pairing screen (address, PIN, QR) | **long** | The user is typing on a computer, not on the device. |
| Music Now Playing, visualiser, every other screen | normal | Uses `T`. Screen-off listening is the main battery saving. |
| Settings, while editing this row | normal | Each `Left`/`Right` is input, so it cannot fire mid-edit. |

## 6. Power key and battery

- Power short press with the screen **on**: lock and screen off at once (`ACT_SLEEP`; user decision 2026-12-12, no setting since 2026-12-13). The idle clock and `sys_hw_power_key_blocked()` do not interact; on resume the clock restarts.
- Low-battery toasts (10 %, 5 %) do **not** wake the screen. If one fired while off, show it once on wake: `battery low · N%`.
- Critical battery (≤ 2 %) shuts down cleanly whether the screen is on or off.
- Charging does not keep the screen on.

## 7. Edge cases

| Case | Behaviour |
| :--- | :--- |
| Brightness at the 10 % minimum | Dim still goes to 40 % of it (4 %). The dim path writes the raw level and may go below the 10 % user floor; the saved `brightness` pref never changes. |
| Brightness key pressed during dim | Restores first, swallowed, like any press. |
| Theme | No effect. Nothing is drawn; dim and off are backlight only, so they also work on the game direct-frame path. |
| Toast arrives while off | Not shown, no wake. Only the battery toast is replayed on wake. |
| Headphones plugged/unplugged while off | Audio routes as usual. No wake. |
| Track change, queue ends while off | No wake. |
| Video ends while the screen is on | Block is released; clock restarts from zero, not from the last press. |
| Control Center or a dialog open | Normal. State under the overlay is kept; wake returns to the same overlay. |
| Value changed from `never` to a time | Clock starts from that press. |
| Desktop preview (no backlight) | `main.c` draws a black fill (alpha 153 for dim, 255 for off) so the flow is testable. |
| Snapshot mode (`dev_snapshot_active()`) | Idle clock disabled. |

## 8. Implementation contract

New module `frontend/src/core/idle.{h,c}` (add to `SRCS` in `frontend/Makefile`). It lives in `core/` so domains may include it.

```c
typedef enum { IDLE_ON, IDLE_DIM, IDLE_OFF } idle_state_t;
void         idle_init(int timeout_s);   /* 0 = never */
void         idle_set_timeout(int s);    /* settings row, applies now */
int          idle_input(void);           /* call for every input; 1 = swallow it */
void         idle_poke(void);            /* activity that is never swallowed (game pad) */
void         idle_inhibit(int delta);    /* +1/-1 block: never dim (balanced counter) */
void         idle_relax(int delta);      /* +1/-1 long: max(T, 300 s) */
idle_state_t idle_tick(unsigned now_ms); /* once per frame; returns state */
void         idle_resume(void);          /* after suspend: state on, clock = now */
```

`core/sys_hw.{h,c}` additions:

```c
void sys_hw_backlight_level(int pct); /* 0..100 raw write, does not touch g_brightness */
void sys_hw_backlight_off(void);      /* level 0 + panel backlight disable where the path supports it */
void sys_hw_backlight_on(void);       /* enable + restore g_brightness */
```

- **`main.c`:** call `idle_input()` before every `shell_dispatch()` (keys, pad, joy, hat) and in `poll_power_key()`; drop the event when it returns 1. Vol keys while off bypass the swallow and go to the mixer. After the event loop call `idle_tick(now)`; on a change to `IDLE_OFF` send the game pause, then `sys_hw_backlight_off()`. While `IDLE_OFF` skip render and blit and sleep in `main_wait()` (`src/main_wait.c`, see "Idle wait" below). After a suspend call `idle_resume()`.
- **Fades** are stepped by `idle_tick` (one `sys_hw_backlight_level` write per frame); no thread.
- **Domains** call the counters on enter/leave, always balanced: media `idle_inhibit` while video is playing (not paused); games `idle_relax` while unpaused and `idle_poke()` from the pad poll in `retroarch.c`; reader/photos `idle_relax`; files and OTA apply `idle_inhibit`. No domain reads or writes the backlight.
- **Persistence:** `screen_off=<seconds>` in `settings.conf`; `0` = never; missing or unknown value = `30`. Add `int screen_off_s` to `sys_prefs_t`, load/save beside `brightness`. Allowed: `15, 30, 60, 120, 300, 0`.
- **Budget:** `idle.c` stays well under the 400-line cap; no new library dependency.

## 9. Test checklist

- [ ] Fresh install: value shows `30 seconds`; screen dims at 25 s, off at 30 s.
- [ ] Each value fires at its time; `never` never dims after 10 min.
- [ ] Setting survives reboot; a hand-edited bad value loads as `30 seconds`.
- [ ] Wake with every listed button: UI state is identical to before (cursor did not move, nothing opened).
- [ ] Holding the waking button does not auto-repeat into the UI.
- [ ] Press during dim restores light and does nothing else.
- [ ] Power short press while off wakes; a second press turns the screen off again. It never suspends.
- [ ] Vol keys while off change volume and keep the screen off.
- [ ] Sticks, FN switch, headphone plug, charger plug do not wake.
- [ ] Music plays through off, across track changes, for 30 min.
- [ ] Video playing for 10 min: no dim, windowed and fullscreen. Paused video: off at `T`.
- [ ] Game with no input: dims at 4 min 55 s, pauses and turns off at 5 min; wake shows the pause drawer. Paused game: off at `T`.
- [ ] Web Companion upload continues with the screen off.
- [ ] OTA apply: screen stays on for the whole apply.
- [ ] Brightness 10 %: dim is visible; after wake brightness is 10 % and `settings.conf` is unchanged.
- [ ] Battery toast while off does not wake; shown once on wake. Critical shutdown works while off.
- [ ] Idle with nothing playing for an hour: still reachable (ssh), wakes at once.
- [ ] Hold power › sleep: music stops, suspends; power wakes it on the lock screen.
- [ ] Inhibit counters return to zero after leaving each screen (log on `shell_back`).
- [ ] Desktop preview shows dim and black; `./scripts/check-architecture.sh` passes.

## 10. Display off, sleep, lock screen (REQ §4.6, §5.4.2, §5.10.1)

Added 2026-12-06 (`shell/shell_power.c`, `shell/lock_screen.c`, `shell/lock_draw.c`, `core/lock.c`, `core/idle.c idle_force_off`).

| Setting (`settings.conf` key) | Where | Values | Default |
| :--- | :--- | :--- | :--- |
| video at screen off (`video_off`) | power & sleep | `pause` (0) · `keep audio` (1) | pause |
| lock screen (`lock_on_wake`) | privacy & history | off · on | on (user decision 2026-12-12: the screen going off locks, like a phone) |
| passcode (`passcode=` line in settings.conf, salted hash) | privacy & history | off · on (opens the passcode pad: set, or change / remove after the current code) | off |
| do not disturb (`dnd`) | Control Center tile `do not disturb` | off · on | off |

- **Power button** (no setting since 2026-12-13, user decision D7; the `power button` row and its `power_key` pref were removed): a short press always locks and turns the screen off, like a phone; it never suspends (docs/ux/03 §2c).
- **Display off** (short power press): `idle_force_off()` turns the backlight off at once, even while a video or slideshow would block dimming. Music keeps playing; a playing video pauses unless `keep audio`. Any button wakes (swallowed, §4); vol keys work dark.
- **Sleep timer** (Control Center): off → 15 → 30 → 60 → 90 min → off. On expiry: pause music and video, screen off and locked. No suspend. The tile and the lock screen show the time left (no toast: the tile already says it). Not saved across a restart.
- **Lock screen:** with `lock screen` on, the lock engages when the screen goes off (timeout or display off) and before a suspend, so the first lit frame is already the lock; the power key always locks. Unlock: **B**, then the passcode if one is set (4 D-pad presses, 5 wrong tries = 30 s wait, B back) (user decision). While locked only vol, brightness, the media key, power, A (or X: play / pause) and, with a song loaded, L1 / R1 (prev / next) act; any other key shows `press b to unlock`. The lock screen goes dark after 10 s without input; the lock stays. Full spec: `docs/ux/03-system-flows-and-states.md` §3.
- **Forgotten passcode (recovery, no reset needed):** delete the `passcode=` line in `.pocketos/settings.conf` on the SD card from a computer (or `sed -i /^passcode=/d /mnt/SD1/.pocketos/settings.conf` over ssh, then restart the UI). The line only holds a salted hash.
- **Do not disturb:** a toast within 1.5 s of a press is feedback and always shows. Other toasts are notifications: kept (last 10) in Control Center > `do not disturb` > X, and silent while do not disturb is on unless they are errors (low battery is an error toast).

## Idle wait (main loop, `src/main_wait.c`)

The screen-on loop runs at full rate (~60 fps; 30 fps on the sticks test page) only while something moves: input in the last 2.5 s, a tween, a game, a playing video, a sliding toast / OSD, a modal overlay, a running network job, a held key, the visualiser. Otherwise it sleeps in one `poll()` on:

- a second read-only fd on the `PocketOS-Gamepad` evdev node (found by `EVIOCGNAME`; SDL reads its own fd, ours is only drained),
- the power key and headphone jack evdev fds (`main_power.c`, `main_jack.c`),
- the `core/wake.h` pipe: worker threads call `wake_signal()`, and an SDL event watch signals it for every `SDL_PushEvent` from another thread (mpv frames, covers, photos, reader pages, job results), so existing "push an event to wake the loop" code needs no change.

The timeout is the per-state tick (`media_screen_wait_ms`: 1 Hz, 4 Hz on a player), cut short for a static toast's fade-out or an OSD's end (`shell_hud_wait_ms`), and for a held power key's long press. SDL 2.28's dummy video driver has no real `SDL_WaitEventTimeout` (it polls every 1 ms: ~900 wakeups/s measured), so that is only the fallback (desktop preview, pad node missing).

**Still frames:** after a timed-out wait with no input, on Home with nothing on top, the frame is not rendered or blitted when nothing it shows changed (clock minute, battery, Wi-Fi bars, Bluetooth audio, music / video position and title, recent activity, toasts, lock); the shell's non-drawing per-frame work (`shell_frame_ticks`) still runs, and a full frame is drawn at least every 10 s. The lock screen skips its own unchanged frames (`lock_frame_same`).
