# Chapter 3 — System Flows, Modals, States & UX Gap Audit

This chapter specifies **Settings (all 9 categories, including Gaming & Emulator Settings Visibility and Privacy & History Retention)**, **Control Center**, **Lock Screen & Pocket Protection**, **Boot / First-Run / Standard Dialogs**, the **Complete Empty & Error States Matrix**, and the **Engineering UX Gap Audit (`G-01`–`G-14`)** against the current mock and C11/SDL2 codebase.

---

## 1. Settings (as built 2026-12-24)

Code: `frontend/src/domains/settings/`. Start at `settings_screen.c` (views and buttons); the rows are one table in `settings_rows.c`. How to add a row: `docs/common-workflows.md` Recipe 4.

### 1.1 Screens and buttons

| Screen | Console UI | Modern UI |
| :--- | :--- | :--- |
| home | 3 × 3 tiles: icon, name, one line of state, "N changed" | list of categories at the left, the focused category's rows beside it |
| a category | rows over the full width | the same rows beside the list |

- **home:** D-pad moves · `A` open · `X` find · `Y` what you changed · `B` back or home.
- **a category:** `Up`/`Down` row · `Left`/`Right` change the value (stops at the ends) · `A` = the row's own job: a switch flips, a choice shows all its choices, a page opens · `X` factory value (only on a changed row) · `L1`/`R1` category · `B` categories. In both interfaces `Left` never leaves the list (user decision 2026-12-24).
- **All choices** (`settings_choice.c`): each choice with a line of meaning and a check on the one in use. Nothing changes until `A`.
- **Focused row's help:** one or two lines under the list (three at extra large). Rows have no second line and no icon. A changed row's help starts with `factory: X.`; live rows (ssh, usb, side switch, home button, clock) say what is true now.
- **what you changed** (`Y`): only the rows that differ from the factory value, under their category. `A` go to the row, `X` factory value. Never counted: volume, brightness, wi-fi, bluetooth, passcode, incognito, time zone (use, not taste). `button mapping`, `shortcuts`, `calibrate sticks` and `remote login over usb` count but have no `X`: their reset is inside.
- **find** (`X`): the shared keyboard (`core/osk.h`) over names, everyday and older words ("ssh", "hotkeys", "theme") and help texts. Global search has the same rows as its `settings` source (`core/set_index.h`).
- A dot marks a changed value, in the category list and on the row; focus is fill, never a border.
- No advanced doors: every row is on screen in both interfaces. `text size` only sizes Console UI and says `console only` in Modern UI.

### 1.2 The nine categories

Headings inside a category are in brackets. The keys and numbers in `settings.conf` are older than the names on screen and never change with them.

**look**

| Row | Values (factory in bold) | `settings.conf` |
| :--- | :--- | :--- |
| wallpaper *(screen)* | opens a page |  |
| brightness | level |  |
| interface | **console** · modern | `ui_mode` |
| text size | **standard** · large · extra large | `ui_text` |
| animations | **on** · short · off | `ui_motion` |
| light colours *(lights)* | opens a page | `led_template` |
| light brightness | **low** · medium · high | `led_bright` |
| lights when the screen is off | **off** · dim · stay on | `led_screenoff` |
| low battery light | no change · **red** · amber · dim my colours · turn lights off | `led_lowbatt` |

**sound**

| Row | Values (factory in bold) | `settings.conf` |
| :--- | :--- | :--- |
| volume | level |  |
| louder than 100 | **off** · up to 125 · up to 150 | `vol_boost` |
| menu sounds | off · **soft** · clear | `ui_sounds` |
| music keeps playing in games *(while playing)* | off · **on** | `bg_music` |
| game sound level | level, **100** |  |

**connections**

| Row | Values (factory in bold) | `settings.conf` |
| :--- | :--- | :--- |
| wi-fi | opens a page |  |
| bluetooth | opens a page |  |
| device address | shows a value |  |
| remote login (ssh) *(for computers)* | **off** · on |  |
| remote login over usb | opens a page |  |

**games & apps**

| Row | Values (factory in bold) | `settings.conf` |
| :--- | :--- | :--- |
| carry on where you left off *(games)* | **always** · ask me · never | `game_resume` |
| rewind | off · **on** | `rewind_strip` (the older `game_rewind` is ignored) |
| game art and details | opens a page |  |
| when a playlist ends *(music and video)* | **stop** · start again · repeat the song |  |
| videos start | **where you stopped** · at the beginning | `video_resume` |
| video when the screen goes off | **pause** · keep the sound | `video_off` |
| book font *(books)* | **serif** · plain | `reader_serif` |
| book text size | small · **medium** · large · extra large | `reader_size` |
| sort files by *(files)* | **name** · newest · size | `sort_order` |
| show hidden folders | **off** · on | `show_hidden` |

**buttons**

| Row | Values (factory in bold) | `settings.conf` |
| :--- | :--- | :--- |
| check the controls | fills the screen, see §2d |  |
| confirm with | **A right** · B bottom (PocketOS only, games keep their own buttons; user decision 2026-12-27) | `swap_ab` |
| button mapping | opens a page (also in games) |  |
| shortcuts | opens a page |  |
| pen in nintendo ds games *(sticks)* | **SnapStylus™** · mouse style | `duo_pen` |
| a and b in ports | **a right** · a bottom | `port_buttons` |
| short press *(home button)* | **Recents** · pause menu only · nothing · go home | `home_short` |
| hold | **app switcher** · control center · screenshot · nothing | `home_long` |
| what it does *(side switch)* | **silent** · lock buttons · do not disturb · performance · lights · silent + lights off · off | `side_fn` |
| swap its on and off | **off** · on | `side_invert` |
| calibrate sticks *(sticks)* | opens a page |  |

**battery & sleep**

| Row | Values (factory in bold) | `settings.conf` |
| :--- | :--- | :--- |
| screen goes off after | 15 seconds · **30 seconds** · 1 minute · 2 minutes · 5 minutes · never | `screen_off` |
| speed | **balanced** · save battery · fastest | `cpu_profile` |
| wi-fi rests when the screen is off | off · **on** | `wifi_ps` |

**lock & privacy**

| Row | Values (factory in bold) | `settings.conf` |
| :--- | :--- | :--- |
| lock when the screen goes off | off · **on** | `lock_on_wake` |
| passcode | opens a page |  |
| incognito | off · on | `incognito` |
| clear history | opens a page |  |

**date & time**

| Row | Values (factory in bold) | `settings.conf` |
| :--- | :--- | :--- |
| set by itself over wi-fi | off · **on** | `time_auto` |
| set it now | opens a page |  |
| date and time | opens a page |  |
| time zone | opens a page |  |
| clock | **14:05** · 2:05 pm | `time_24h` |

**system**

| Row | Values (factory in bold) | `settings.conf` |
| :--- | :--- | :--- |
| updates | opens a page |  |
| look for updates | never · **once a day** · once a day + download | `auto_update` |
| storage | opens a page |  |
| backup and restore | opens a page |  |
| go back to the version before | opens a page |  |
| about | opens a page |  |
| reset settings | opens a page |  |

**Notes**

- **screen goes off after:** music keeps playing with the screen off. The handheld never sleeps by itself; hold `Power` › `sleep` (`docs/ux/screen-timeout.md`).
- **power button:** no setting (removed 2026-12-13, D7): a short press always locks and turns the screen off (§2c).
- **home button, side switch:** §2b. **passcode:** §3.3. **wallpaper:** `docs/ux/lock-wallpaper.md`. **lights:** `docs/ux/customization.md`. **date & time:** `docs/date-time.md`.
- **shortcuts → in-game shortcuts** (read-only list, as built 2026-12-06): while a game plays, modifier (menu) + `B` pause menu · `A` reset · `Y` / `X` quick save / load the last one · `Left` rewind (film strip) · `Right` (hold) fast forward ("»" mark with the speed while held; speed and "leave it on" are in the pause menu) · `L1` screenshot · `Start` quit with auto save. Table and codes: `docs/brick-pro-hardware.md` "In-game shortcuts". `rewind` (games & apps) is on from the factory and works in NES, SNES, Mega Drive, GB, GBC and GBA games only. `a and b in ports`: `a right` = the PocketOS layout, `a bottom` = Xbox layout; read by `pocket-port-run` at each port launch (`docs/portmaster-integration.md` §12.2).
- **shortcuts → modifier + volume: brightness** (on by default): hold the modifier (menu) and press volume to change brightness, hold to repeat; works in menus, games and ports. The modifier then acts on release.
- **storage:** what fills the card, per category; `X` measures again (`docs/system-maintenance.md`).
- **Updates (as built 2026-12-13, states and keys in `docs/system-maintenance.md` §Updates):** one panel: `check for updates` → `available` (size, scrolling "what's new"; `download` · `later`, which asks `tomorrow` · `next week` · `skip this version`) → `downloading` (`pause`; leaving the screen keeps it going) → `paused` (`resume` · `later` · `delete download`) → `ready to install` ("before you install": a few minutes, restarts by itself, keep it on, nothing of yours is touched, goes back by itself if the new system can't start; `install and restart` · `later`) → `installing` (one bar, B ignored) → restart → toast `updated to PocketOS X` or `X didn't start: back on Y, nothing was lost`. Packages are refused with "this update isn't signed by PocketOS" when the system carries the release key and the signature is missing or bad (`docs/ota-architecture.md` §3.1). A package copied to `updates/` on the card shows as "on the card" and installs without wi-fi. Blockers (battery < 30 % unplugged, card space, no wi-fi) show in a note card before the user presses anything.
- **look for updates:** `never` / `once a day` (default) / `once a day + download`. Check: once a day, only while wi-fi is already connected, never in a game, never turns the radio on. Download: only on the charger. Install: always the user. A new version shows once as a toast, then as a dot on Home's settings tile, the system category and the updates row until installed or skipped.
- **go back to the version before:** switches to the other slot with an explanation and `cancel` first; says "none yet" when no update has been installed.
- **Ko-fi (2026-12-26, `settings_kofi.c`):** the about page shows the QR code of the Ko-fi page beside the facts; the row `Support PocketOS` (focused first) enlarges it, `Licences` is under it.
- **About (as built 2026-12-13, D8, `domains/settings/settings_about.c`):** value = the version. Panel: `PocketOS` version (`/etc/pocketos/version`), device `TrimUI Brick Pro`, build date (the image's `/etc/os-release` date; `desktop build` on a computer), system slot, card free space, then a `licences` row: `A` opens the NOTICE that ships at `/usr/share/pocketos/NOTICE` (installed by `os/package/pocketos-ui`) as scrolling text (`Up/Down` a line, `Left/Right` / `L1/R1` a page, `B` back). 

### 1.3 Planned, not built

From the requirements; none of these has a row: network shares, airplane mode, colour temperature, output route and equalizer, sleep timer, key repeat rate, rumble, FN key actions, default emulator per console, emulator settings visibility (§6.3 of the requirements), history retention and export, hiding lock screen metadata, rescan library, clear thumbnail cache, second card eject and format.

---

## 2. Control Center Overlay (`MENU` / `HOME`)

Triggered from **any screen** (except while Locked or inside a RetroArch game, which opens the In-Game OS Overlay). Preserves underlying screen state completely.

### 2.1 Layout (as built 2026-12-26: what you change on the left, what plays on the right)

**Design direction** (user: "really messy, need clean looking", "do they need all of that for their daily driver?", "media control, like iOS"). Two columns. Left: the few things used every day. Right: the **media card**, the same card with the same keys as in the in-game menu (chapter 2 §1.5), in the same lower right corner of the screen. One surface per item, no outlines, one focus. Both interfaces share one layout and one drawing (`shell/control_center.c`, `shell/cc_draw.c`; items `cc_item_t` in `shell/shell_priv.h`).

```
14:05  sat 26 dec                              86% [battery]
volume      ▬▬▬▬▬▬▬▬▬  80      |         cover
brightness  ▬▬▬▬▬▬▬▬▬  80      |         title
wi-fi         | bluetooth      |         artist
do not disturb| sleep timer    |  ▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬▬
settings      [| art 18%  ||]  |  [L1 |<]  [ X || ]  [>| R1]
                               |  L2 R2 volume 85%   Y music list
```

- **Sizes.** Console: panel `952 × 604` at `(36, 84)`, card 448 wide, sliders and settings 72 px. Modern: `904 × 612` at `(60, 82)`, card 404 wide, rows 64 px. Nothing scrolls, also at 115 % and 130 % text.
- **Switches** (wi-fi, bluetooth, do not disturb, sleep timer): a round icon over the name and one line of state (network or device name, `off`, `unavailable`, `3 kept`, `15 min left`). **On = the disc takes the accent colour**, so it reads the same with the focus plate on the tile.
- **`art 18%`** (or `details 18%`) shares the settings row only while a game art job exists; `A` pauses / resumes it.
- **Media card** (`domains/media/media_card.c`, drawn and driven through `media_session.h` `media_card_*`): cover, title, artist (over bluetooth `artist · <device>`), a thin position bar, then three keys that carry their physical button: **`L1` previous · `X` play / pause (the one yellow key) · `R1` next**. Under them, quiet: `L2 R2` music volume (songs only) and `Y` the music list. Never a focus stop: one press acts at once and flashes its key. Next is dim on the last item with repeat and shuffle off (`this is the last song`). A video shows `video`; its keys pause and step the queue.
- **Nothing playing:** `nothing playing` and one key, `X pick music` (opens the list; `Y` does too). Service down: `music isn't available`, no keys.
- **Music list (`Y`):** `media_quick_*` in the left column while the card stays: `up next · playlists · albums · songs` with `Left` / `Right`, `A` plays or opens, `B` / `Y` goes back. The card's buttons keep working.
- **Moving:** `Up` / `Down` walk the rows, wrap and keep the column; `Left` / `Right` turn a slider (±5, ±10) or step between two tiles. Opens on volume.
- **Buttons:** `A` on volume mutes the speaker (the side switch's `silent`: the level is kept, headphones and bluetooth still play; a volume step unmutes it again, but never against the side switch, §2b), on a switch toggles, on sleep timer steps off → 15 → 30 → 60 → 90. `START` opens the focused item's page: networks, devices, notifications, else Settings. `SELECT` opens the player. `B` (first out of the list or notifications) or `MENU` closes and restores the focus beneath.
- **Hint bar:** the focused item's own keys only; the media buttons are on the card.
- **Frames:** the veiled screen and the empty panel are kept pixels (`cc_backdrop.c`); the cover is scaled and rounded once per song.

**What left the panel (2026-12-26), and where it is:** mute → `A` on volume, side switch `silent` · display off, lock, sleep (dark and locked) → a short press of `Power` · suspend, restart, power off → hold `Power` · incognito → settings › lock & privacy · screenshot → `MENU` + `L1` (or hold home, if set) · wallpaper → settings › look · companion → Files › companion · rescan → music › options › rescan (it scans every library) · storage, version → settings › system · notifications → `START` on do not disturb.

**Incognito** (2026-12-09): while on, nothing you open or search for is added to recent activity. Always off at boot, and a suspend ends it: on wake PocketOS quits a running game (auto save as usual), stops media, goes Home and toasts `incognito ended`.

---

## 2a. Music shortcuts on every screen (as built 2026-12-23)

Hold `MENU` (the hotkey modifier) and press: **`R1` play / pause · `L2` previous · `R2` next**. They work wherever the UI runs: Home, every library, a video, a book, a photo, Settings, with the Control Center or a dialog open, in a game and on the lock screen. They are the same chords as in a game, so there is one thing to learn (`MENU` + `L1` stays screenshot, which is why previous / next are on the triggers).

- **Feedback:** a toast names the result: `playing · <title>`, `paused · <title>`, `next · <title>`, `previous · <title>`; `this is the last song` / `this is the last video` at the end of the queue with repeat and shuffle off; `nothing playing. press menu, then x` when there is nothing to act on; `the music service isn't answering` when the daemon is down.
- **A video is current** (also in a mixed queue): play / pause toggles the video; previous / next step the queue, so they may land on a song. While a game is loaded a current video is treated as nothing loaded (a game and a video never play together).
- **A plain `MENU` tap still opens the Control Center** and `MENU` + volume is still brightness. With the default settings nothing changes in timing: `MENU` already acted on release. Only with settings › buttons › shortcuts › "brightness with volume" turned **off** did `MENU` act on press outside games; it now acts on release there too (a hold of 0.4 s sends it anyway).
- **What wins:** a binding the user made in settings › buttons › shortcuts on the same chord wins, and the settings page refuses a new binding on `R1` / `L2` / `R2` with the modifier (`… which is next song everywhere`), except `play / pause = modifier + r1`, which is the same job. The side switch's `lock buttons` blocks them like every button.
- **Lock screen:** the chords work as the existing play / pause hotkey always did; they change the music only, never unlock and never skip the passcode. The lock card shows the song.
- **PortMaster ports** keep all their input: the UI is not running there and `pocket-inputd` passes `MENU` + `R1` / `L2` / `R2` through untouched (`hk_set_port()`).
- Code: `daemons/pocket-inputd/hotkey.c` (`music_key()`), `frontend/src/shell/shell_music.c` (`shell_music_key()`, before the lock and every screen in `shell.c`); chord table in `docs/brick-pro-hardware.md`.

## 2b. Home button and side switch (as built 2026-12-06)

### Home button
- **Press (short, released before 0.6 s):** `Recents` (default, user decision 2026-12-27, `game_overlay_recents_key()`): outside a game it opens Recents from anywhere, pressed again it goes Home. In a game it opens Switch game on the running game; pressed again, or `B`, goes straight back into the game (from the in-game menu: back to the menu). No other game to switch to: a toast, the game goes on. A saved choice of the old default (`home_short=0`) becomes this one. `go home` = from any app back to Home; the stack resets to Home and every app keeps its own state and cursor (as with `B`). An open Control Center or app switcher closes first. **In a running game** the first press opens the pause menu; a second press goes Home with the game **kept loaded and paused in memory** (the in-process core simply stops ticking; Games or the switcher brings back the pause menu, nothing is lost; the auto save still happens when you quit from the pause menu). While a game is kept loaded, other games cannot start ("quit the running game first") and UI sounds stay quiet. `pause menu only` = only the in-game pause; `off`.
- **Hold (0.6 s):** `app switcher` (default) = a static panel (`switch app`, Keybed `kb_panel`, 72 px rows with 36 px app icon, 22 px name, 18 px context line: "paused · <game>", the track, the last video / book) listing the 4 most recent apps other than the current one (games, music, video, reader, photos, files, settings, search; Home is not listed). `Up/Down` + `A` jumps (Home stays under it, so `B` from the app returns Home), `B` / `HOME` / `MENU` closes. A running game is paused when it opens. No thumbnails, nothing animates. `control center` (pauses a running game first) · `screenshot` · `off`.
- **Hotkeys rule:** while HOME is the hotkey modifier or a single-press hotkey (settings → buttons → shortcuts), both home rows read "off: home is used by hotkeys" and HOME does only its hotkey job.

### Side switch
- Two positions, level based; raw 1 = on (the test unit shipped at raw 0 = off); `side switch direction: flipped` swaps them. The current state is applied when the UI starts; starting muted by it says `Muted by the side switch` once per start of the handheld. The UI also starts anew after every port: a mute or unmute by hand (`A` on the Control Center's volume) is kept in `/run/pocketos/side-hand` until the switch is moved or the handheld is turned off (2026-12-26, `scripts/test-side.sh`); each flip toasts (shown even with do not disturb on, it is a user action).
- `silent`: speaker off (amp held low) and no UI sounds; headphones and bluetooth keep playing. Top-bar mute glyph; toast `silent on` / `silent off`. `A` on the Control Center's volume sets the same speaker mute (2026-12-13, D19). Volume keys never undo the switch (user decision 2026-12-27): the level changes, the speaker stays silent, and `Muted by the side switch · slide it for sound` under the bar of the volume display says why (Control Center too); with headphones or bluetooth there is no message, they play.
- `lock buttons`: pocket protection without the lock screen: every button except power is ignored and does not wake the screen; a running game is paused; music and video keep playing. Top-bar lock glyph; a press while the screen is on toasts `buttons locked · slide the side switch to unlock` (at most every 2.5 s). Ports (PortMaster) are not covered.
- `do not disturb`: switch on/off = do not disturb on/off (moon glyph in the top bar while on, also when set from the Control Center).
- `performance`: on = turbo cpu profile (speed glyph), off = the profile saved in power & sleep.
- `lights`: on = LEDs follow the customization template, off = all LEDs dark, except a red or amber low-battery warning (the warning is a safety signal, so it still shows).
- `silent + lights off`: the one combined preset ("stealth"): on = silent and LEDs dark.

## 2c. Power button (as built 2026-12-11)

`main.c` `poll_power_key()` reads `KEY_POWER` from evdev; short press = `ACT_SLEEP` on release, hold = `ACT_POWER_LONG` after 1.2 s **while still held** (the release that follows does nothing). Code: `shell/shell_power.c` (short press), `shell/power_menu.c` (dialog). **Phone style** (user decision, 2026-12-12): a short press turns the screen **off at once** and engages the lock **silently**; the lock screen is never seen on the way down, only on the way back. **Never an immediate suspend** (user decision, 2026-12-12): the press only locks and turns the screen off. The device never suspends by itself (user decision, 2026-12-26): the only way is hold `Power` › `sleep`, which locks, stops the music and suspends. A playing video pauses unless "video at screen off" keeps its audio. pocket-musicd also reopens the audio device if playback stalls for 4 s (a killed dmix owner).

| Situation | Short press | Hold (1.2 s) |
|---|---|---|
| Any screen, screen on | Screen off at once and the lock engages silently (whatever `lock screen` in privacy says); no suspend. Wake = the lock screen. | Power dialog. |
| Power dialog open | Closes the dialog (same as `cancel`), never sleeps. | Nothing (the dialog stays, focus unchanged). |
| Locked | Screen off, the lock stays. | Power dialog over the lock screen; its keys go to the dialog, the lock bar shows the dialog hints and the lock does not go dark while it is open. `cancel` returns to the lock. |
| In a game | The game pauses (lock), screen off. | The game pauses into its drawer, then the dialog. `cancel` leaves it paused in the drawer. |
| Video playing | Paused by the sleep. | Paused, then the dialog; `cancel` leaves it paused. |
| Screen off (display off / idle) | The press only wakes the screen (no sleep on release). | The press wakes the screen; still held at 1.2 s opens the dialog. |
| Asleep (suspend) | Wakes; the wake press and release are dropped (1.5 s grace). | Wakes only (the grace drops the hold). |
| Side switch `lock buttons` | Same as unlocked/locked above: power always passes. | Dialog opens; its D-pad / A / B are filtered by the switch, a power press closes it. |

**Power dialog** (`power`, a shell modal over any screen, `shell/power_menu.c`; the screen underneath keeps drawing with its focus suppressed). It is the **shared destructive confirmation** (user decision 2026-12-13, D4), the same panel in the same place as settings › lock & privacy › clear history and recent activity › clear: `kb_panel` with the 2 px control edge, modern `680 × 340` at y 188, console `820 × 400` at y 170; title (26 px / `heading_px`), a muted body line, keys bottom left sized to their words, `cancel` (green `KEY_ESC`) **first and focused**, then the actions. Held power: title `power`, body `sleep stops the music and uses the least battery. press power to wake. a game is paused, not saved.`, keys `cancel` · `sleep` (`KEY_MOD`, `shell_sleep_request()`; modern panel `760` wide for four keys) · `restart` (`KEY_MOD`) · `power off` (red `KEY_DNG`). `Left/Right` or `Up/Down` move, `A` confirms the focused key, `B` cancels. `power off` / `restart` call `shell_power_request()` (the calm `powering off…` / `restarting…` screen, settings saved). Hint bar: `choose · ok · cancel`, right meta `power`; under a fullscreen screen the chips sit in the panel. Removing one recent-activity entry needs no dialog (its toast says what happened); reset settings keeps hold `A` 2 s. Snapshot key: `power-long`.

## 2d. Check the controls (as built 2026-12-31)

First row of Settings, Buttons; look: `docs/controller-test-mock.html`. The lower half of the handheld as a picture, dark at first: what works lights up, 25 things (22 buttons, the side switch, two sticks). Power is not part of it.

- **Nothing does its job in there**, not even Home, Menu, volume and the side switch: `pocket-inputd` sends every button to the page alone (`docs/brick-pro-hardware.md`, "Controls configuration"). With the screen off or a dialog open, the buttons work as always.
- **Simple on purpose (the owner, 2026-12-31):** one press and one roll each are enough. No press counting, no double-press check, no "press it ten times".
- **Out:** hold `B` or `Home` for 1.2 s, then let go. A stuck `B` leaves only `Home`. `X` held the same way opens Calibrate sticks once a stick has a fault, and `B` there comes back to a fresh check.
- **Faults it names (yellow, with a mark):** a button down for 10 s is stuck, also when it was down before the page opened; a stick that misses a side after a round and a half (a better roll clears it); a stick that rests off centre (raw position with the saved calibration, no deadzone).
- **Lights and buzz:** each stick's ring shines as far as it is pushed, F1, F2 and the shoulders while held; `L3` / `R3` buzz while held. Whether they did is for the user to say.
- **Code:** `settings_check.c` (page), `settings_check_judge.c` (faults and sentences, no clock and no SDL), `settings_check_draw.c`, `settings_check_text.c`, `core/pad_test.c` (the pipe). Pictures: `scripts/gen-controls.py`. Only the parts that changed are drawn again. Test: `scripts/test-controls.sh`.
- **In the new look (2027-01-01, `settings_check_dots.c`; shared pictures `settings_check_pics.c`):** the D-pad, the four buttons and the sticks stay the moulded 3D ones (the owner), everything else is flat: dot letters, a count in dots, a ring of dots round each stick, cream for what works (dark parts in light mode), orange only for what was touched last, red for a fault.

## 3. Lock Screen & Pocket Protection (as built 2026-12-12)

Phone-style. Always drawn in a dark palette (no glare when waking in a dark room): Frost falls back to Onyx, Onyx and Smoke keep their own; the power dialog, OSD and toasts over the lock use the same palette. Code: `shell/lock_screen.c` (state, keys), `shell/lock_draw.c` (screen, frame skipping), `shell/lock_pad.c` (dots, settings pad), `shell/lock_music.c` (music card), `core/lock.c` (passcode hash).

### 3.1 Entry, layout & keys

- **Entry:** every short press of `Power` (screen off at once, lock engaged silently, §2c); screen timeout / sleep timer with privacy `lock screen` on. The side switch's `lock buttons` is a lighter input filter without this screen (§2b).
- **Wake:** a press while the screen is off only wakes it, on the lock screen (the wake-press guard: nothing skips or unlocks blind). From suspend the power press wakes it (1.5 s grace).
- **Lock screen (calm, no bars):**
  - One centred status line at the top, muted: lock glyph, the wi-fi glyph exactly as in the top bar (off, unlit or 1–4 bars; hidden on hardware without a radio; added 2026-12-13), battery glyph + `86%`, `· 2 notifications` when there are any, `· sleep 12 min` when the sleep timer runs.
  - A big medium-weight tabular clock (modern 184 px, console 208 px) and the date under it (`friday 11 december`, muted).
  - A song loaded: the clock steps up (120 / 132 px) and the now-playing card (§3.2) sits under the date.
  - **Wallpaper** (2026-12-13, `docs/ux/lock-wallpaper.md`): one of 68 stock pictures, a cropped photo, or plain; `hills` until something is chosen. On a picture the date, status line and hint take the full text ink and the hint gets a dark see-through pill.
  - One centred hint at the foot: `[B] unlock`. A wrong key shows `press b to unlock` above it for 1.8 s (user decision 2026-12-12: B unlocks, A plays / pauses).
- **Unlock:** `B` (user decision 2026-12-12). No passcode: unlocked at once, back to the exact screen. With a passcode: the entry (lock glyph, `enter passcode`, `4 presses of the d-pad`, four dots, hint `[D-Pad] enter  [B] back`). Each D-pad press fills a dot (a small tonal disc becomes a larger ink disc). Wrong: the dots turn red and shake sideways (420 ms, damped), `wrong passcode`, then clear. 5 wrong tries: a 30 s wait, shown as `too many tries · try again in 28 s` (counts down once a second; B still moves between the lock screen and the entry). `B` goes back to the lock screen.
- **Allowed while locked:** volume, brightness, the media key, power (short: sleep / display off, the lock stays; hold: the power dialog over the lock, its hints in a bar); `A` (or `X`) play / pause (song or video); with a song loaded `L1` prev and `R1` next. Nothing else reaches a screen.
- **Auto screen-off:** after 10 s without input the panel goes dark, the lock stays (not while the power dialog is open).
- **Side switch `lock buttons`:** blocks everything but power, the lock screen's keys included.
- **Incognito:** the end-of-session rule is unchanged: after a sleep it stops media, quits the game and goes Home behind the lock, so unlocking lands on Home.
- **Motion and power:** the only animation is the wrong-code shake, on input. The locked loop ticks at 1 fps, and `lock_frame_same()` fingerprints what is on show (minute, battery, notifications, sleep-timer minute, entry state, flash, countdown, song, play state, whole-second position, cover): an unchanged frame is neither drawn nor blitted. Paused music = a static panel; playing = one redraw a second.

### 3.2 Music on the lock screen

A song is current (playing or paused; a stopped one is gone; `lock_music_on()`: a track, not a video item). A video item keeps the plain lock screen (X still plays / pauses it).

- **Card:** one tonal `surface` card (800 px wide, radius 28 / 32), no inner box: the cover at 200 / 224 px with round corners (a music-glyph tile while it loads or when there is none), then title, artist, a single row `0:42 ━━━━━━── 3:15` (6 px line, `surface_2` track, ink fill; `stopped` in place of the line when stopped), and three keys: `prev` (`L1` chip + glyph, `KEY_MOD`), a wide yellow `play` / `pause` (`X` chip + glyph + word, `KEY_PLAY`), `next` (`R1` chip + glyph).
- **Keys:** `A` toggles play / pause (as in the music player; `X` is an alias), `L1` / `R1` step at once on press. `R1` on the last song with repeat and shuffle off shows `last song`. `B` unlocks (user decision 2026-12-12).
- **Cover:** scaled once per song into its own texture, never per frame; freed before the renderer goes.

### 3.3 Passcode (settings › lock & privacy › passcode)

- **Code:** 4 D-pad presses (up / down / left / right; 256 codes).
- **Set:** new code, then the same again (`those did not match, start again` + shake on a mismatch). **Change / remove:** the current code first (same 5-try / 30 s rule), then `change` (new + confirm) or `remove`. `B` cancels at any step (`passcode unchanged`).
- **Storage:** only `passcode=<salt>:<hash>` in `settings.conf` (`.pocketos/settings.conf` on SD1): a random 64-bit salt from `/dev/urandom` and a 64-bit hash iterated 20 000 times. The code itself is never written anywhere. With only 256 codes, anyone with the card can recover the code offline; the hash only keeps it out of plain sight. The real protection on the device is the 30 s wait after 5 wrong tries, and the passcode is about a borrowed or lost handheld, not about the card.
- **Forgotten code:** take the SD card to a computer (or use ssh, when it was turned on) and delete the `passcode=` line in `.pocketos/settings.conf`; the device then unlocks with B alone. The Settings row help says so. The older `.pocketos/lock.conf` (L1 + R1 unlock code) is no longer read.
- **Snapshots:** `scripts/snapshot-ui.sh` takes `POCKETOS_PREFS=<file>`; a file with a `passcode=` line tests the entry.

---

## 4. Boot Splash, First-Run & System Dialogs

### 4.1 Boot Splash (`1024 × 768` Fullscreen)

The name in a field of dots, as built: `docs/ux/boot-animation.md`.

### 4.2 First-Run Onboarding Wizard (Requirements §28.1)

As built: `docs/system-maintenance.md` §First-boot setup wizard (6 steps, no theme choice, `Y` skips everything on welcome and skips wi-fi and date & time; one `step n of 6` cue). Original plan, kept for reference: short, controller-first, skippable, 6 focused steps:
1. **Language & Timezone** (select locale + 12h/24h clock).
2. **Choose Theme** (live 3-card picker: **Light Lime**, **Dark Lime**, **Dark Orange**).
3. **Connect Wi-Fi** (optional scan + OSK, or `[Skip for Offline Use]`).
4. **Storage & Media Folders** (detects SD1/SD2, shows default folder tree `Music/`, `Videos/`, `ROMS/`, `Books/`, `Photos/`, offers `[Scan Now]`).
5. **Controls & Power Quick Guide** (visual card explaining `A/B/X/Y`, `MENU` Control Center, `L3` Search, and **Display Off / Audio-Only** vs. **Suspend** + `L1+R1` Pocket Unlock).
6. **Ready** (`[Start Using PocketOS]` → Home).

### 4.3 Standard Modals, Action Sheets & Destructive Confirmations

- **Scrim:** Full-screen `rgba(14, 15, 17, 192)` over underlying screen.
- **Container:** `surface` fill, `2 px accent` (or `border`) outline, `radius 16`, `24 px` internal padding, `24 px` Bold header + `2 px border` divider.
- **Destructive Confirmation Rule (MANDATORY):**
  - Applies to: `Delete File(s)`, `Format SD Card`, `Factory Reset`, `Shutdown`, `Restart`, `Exit Unsaved Game`.
  - **As built (user decision 2026-12-13, D4):** one style for settings › clear history, recent activity › clear, the power dialog and the Control Center's `restart` / `power off`: the same panel in the same place (modern `680 × 340` at y 188, console `820 × 400` at y 170), keys bottom left, `cancel` first and focused, hint `choose · ok · cancel`. Removing a single recent-activity entry has no dialog (a toast); reset settings keeps hold `A` 2 s.
  - **Default focus MUST ALWAYS land on `[Cancel]`** (left button, `surface_2`). Never default focus onto `[Delete]` / `[Format]` / `[Shutdown]`.
  - Destructive confirm button uses `danger` fill (or `warn_bg` + `2 px danger` border) and explicit verb (`Delete 3 Files`, `Format SD2`, `Shut Down`), never generic `OK` or `Yes`.
  - Pressing `B` ALWAYS cancels safely.
- **Loading & Scanning States:**
  - Operations `< 250 ms`: keep chrome steady, no spinner flash (per `docs/empty-states.md` §3.6).
  - Operations `>= 250 ms` (Library Scan, File Copy/Move, OTA Write): display deterministic progress bar (`%` + current item + `[Cancel]` where safe) or calm pulsing 5-dot bar.

### 4.4 Complete Empty & Error States Matrix

All empty states reuse `empty_state_render()` (`FULL` / `COMPACT` / `ROW`) from `docs/empty-states.md` — zero fake demo data, max 1 action pill, hard `16 px` floor:

| Screen | Empty / Error Condition | Preset | Title | Primary Pill |
| :--- | :--- | :---: | :--- | :--- |
| **Home** | Nothing played yet | `ROW` | `Nothing playing yet` | *(Card `A` → Music)* |
| **Music Library** | 0 audio files on SD1 | `FULL` | `No music found` | `Open Files` |
| **Music Player** | No track loaded | `FULL` | `Nothing playing` | `Open Library` |
| **Video Library** | 0 videos / 0 resumable | `FULL` | `No videos found` / `Nothing to resume` | `Open Files` / none |
| **Video Player** | No video loaded | `FULL` | `No video loaded` | `Open Library` |
| **Games** | No ROM folders / 0 ROMs | `FULL` / `ROW` | `No game systems found` / `No games here` | `Open Files` / none |
| **Photos** | 0 images on SD1 | `FULL` | `No photos found` | `Open Files` |
| **Reader** | 0 books / 0 in-progress | `FULL` | `No books yet` / `Nothing in progress` | `Open Files` / none |
| **Files** | No SD / Empty folder / Offline SMB | `FULL` | `No storage found` / `This folder is empty` / `Shares are offline` | `Retry` / none / `Retry` |
| **Search** | Idle / 0 matches | `ROW` / `FULL` | `Search your library` / `No matches found` | none / `Edit Search` |
| **Recent Activity** | No activity yet / Empty filter | `FULL` | `No recent activity yet` / `No <Type> activity yet` | none |
| **Settings (OTA)** | `pocket-update` missing | Degraded Row | Value: `Not available` (inline note when focused) | none |
| **Game Launch Error** | Missing BIOS / No valid emulator | Modal | `Cannot launch game` + actionable missing file/core | `Close` |
| **Playback Error** | Corrupt / unsupported codec | Modal | `Cannot play this file` + codec reason | `Close` |

---

## 5. Comprehensive UX Gap Audit & Remediation Checklist

This audit compares **current `docs/walkman-os-mock.html` / `docs/pocketos-v2-mock.html`** and **live `frontend/src/` C11/SDL2 code** against the **v1.3** requirements (`HANDHELD_ENTERTAINMENT_OS_REQUIREMENTS_v1.3_COMPLETE.md`) and this UX specification.

### P0 — Release Blockers (Must Fix First)

| ID | Surface | Observed Gap (Mock & Live Code) | Required Remediation |
| :---: | :--- | :--- | :--- |
| **G-01** | **Video Player (`walkman-os-mock.html` Scr 4 & `media_screen.c`)** | **No visible, focusable `Fullscreen` button in Video Controls UI.** Mock only shows `[X] Fullscreen` in the bottom hint bar; live `media_screen.c` only exposes `Prev / -5s / Play / +10s / Next`, `Like / Queue / Sleep / Stop`, and 5 chips — zero on-screen Fullscreen control. Also, mock has **no Fullscreen Video Playback screen**, and live `render_fullscreen()` lacks a top HUD bar, quick-settings drawer, and focusable HUD controls. | Add explicit focusable **`[Fullscreen]`** button in Video Controls (Transport Row + Preview top-right pill) alongside `X` hotkey. Implement full `1024×768` Fullscreen Video Playback HUD (auto-hide 3.0s, top title/chapter/clock/battery bar, bottom scrub + focusable quick controls + `Exit Fullscreen`, `Y` quick-settings drawer). Standardize seek to symmetric `±10s`. |
| **G-02** | **Theme System (`core/theme.h` vs. PocketOS UX Spec)** | Live `frontend/src/core/theme.h` still ships legacy `Graphite`, `Paper Light`, and `Pure Black` (13 fields), lacking the 3 official PocketOS themes (**Light Lime**, **Dark Lime**, **Dark Orange**) and semantic tokens (`surface_2`, `accent_light`, `accent_soft`, `focus_border`, `brand_wave`, `hero_*`, `warn*`, `danger`, `lock_*`). | Update `core/theme.h` `THEMES[]` to the exact hex tokens in Chapter 0 §3.1 and update `empty_state.c` contrast checks accordingly. |
| **G-03** | **Music Library & Sub-Screens (`walkman-os-mock.html`)** | Mock jumps straight to Music Now Playing — missing **Music Library Browse**, **Fullscreen Visualizer (15 modes)**, **10-band EQ Sheet**, **Queue/Playlist Sheet**, and **More Sheet**. | Implement/document all 5 flows per Chapter 1 §2.1–2.4; ensure `[Visualizer]` dock button and `X` both launch Fullscreen Visualizer. |
| **G-04** | **RetroArch In-Game OS Overlay (`domains/games/`)** | Requirements §6.7–6.8 require an OS-native in-game overlay with Save State Manager + Music-While-Gaming controls (`Open Music App` without killing game). Missing from mock and incomplete in live code. | Build In-Game OS Overlay per Chapter 2 §1.5 with session-preserving Music switch and full Quick Settings sections. |
| **G-05** | **D-Pad OSK & Sub-Viewers (`walkman-os-mock.html`)** | Mock omits **D-Pad OSK** layout, **Fullscreen Photo Viewer** (zoom/pan/rotate/EXIF/slideshow), **Active Reader views** (EPUB/Manga/PDF + Quick Menu), **File Multi-Select / Ops / Conflict Dialog**, and **Settings categories 1–3 & 5–9**. | Implement shared D-Pad OSK (Chapter 2 §5.2), Fullscreen Photo Viewer (Chapter 2 §2.2), Active Reader (Chapter 2 §3.2–3.3), File Ops & Conflict Dialog (Chapter 2 §4.1), and all 9 Settings categories (Chapter 3 §1.2). |
| **G-12** | **Unified Recent Activity & Cross-Media History (`§13.5`, Home & `domains/`)** | **Not yet implemented in `frontend/src/`.** Home lacks the Zone 2 `[Recent Activity]` quick-action pill, and there is no canonical cross-media Activity History screen, `Continue` vs. `Recent` distinction (`Resume` only when compatible save state exists), non-jumping new-activity banner, unavailable-source badge, non-destructive `Remove/Clear History` modal, or `Settings → Privacy & History` retention/Incognito controls. | Implement canonical Activity History service + `Recent Activity` screen per Chapter 2 §6, Home Zone 2 entry + Continue vs. Recent rules per Chapter 1 §1.1–1.3, and `Settings → Privacy & History` per Chapter 3 §1.2. |
| **G-13** | **Easy Emulator Settings, Per-Console/Game Selection & Save-Scope (`§5.6.1`, `§6.3.1–6.3.6`, `domains/games/`)** | **Not yet implemented in `frontend/src/`.** Games domain lacks `Console Settings → Default Emulator`, `Game Settings → Emulator Override` (with precedence badges & BIOS/save-state compatibility checks), schema-driven **Beginner-Friendly Emulator Settings** (Graphics/Performance/Controls/Audio/Gameplay + one-tap picture profiles + `Inherited from Console` / `Applies immediately` tags), **Save-Scope Prompt** modal, and global `Settings → Gaming → Emulator Settings Visibility` gating Advanced & Native RetroArch (Expert) surfaces. | Implement per-console/per-game emulator selection, normalized Beginner-Friendly Emulator Settings, sparse-overlay Save-Scope Prompt, and hidden-by-default Advanced/Expert visibility policy per Chapter 2 §1.2–1.4 and Chapter 3 §1.2. |
| **G-14** | **In-Game Quick Settings & Three-Channel Audio Mixer (`§6.7.1`, `§6.8`, `domains/games/` & Audio Service)** | **Not yet implemented in `frontend/src/`.** No three-channel in-game audio mixer isolating **Master Volume** (global persistent, bound to physical `Vol +/-`), **Music Volume** (temporary game-session override defaulting to `Follow Master`, auto-cleared on exit/crash, disabled with `Start music to adjust` when idle), and **Game Volume** (relative to Master, saveable via Save-Scope Prompt), nor Quick Settings sections (`Game Picture`, `Performance`, `Controls`, `Save/Load`, gated Advanced/Expert). | Implement 3-channel audio stream isolation in Audio Service + In-Game Quick Settings overlay per Chapter 2 §1.5, guaranteeing `Follow Master` teardown on normal exit, crash, and forced kill. |

### P1 — High-Priority Ergonomic & Spec Alignment Fixes

| ID | Surface | Observed Gap | Required Remediation |
| :---: | :--- | :--- | :--- |
| **G-06** | **Typography Floor (`media_screen.c`)** | `media_screen.c` draws chip titles at `12 px` (line 302) and `"NEXT"` at `14 px` (line 314), unreadable at 324 PPI on 3.95". | Raise all chip/section labels to **`>= 16 px`** hard floor per Chapter 0 §2.1. |
| **G-07** | **Hardware Keycap Accuracy (`walkman-os-mock.html`)** | Mock Home hint bar displays `[F] Quick` (desktop keyboard shortcut) instead of physical TrimUI Brick Pro `[MENU]` button. | Standardize hint keycaps to `[MENU] Quick`, `[SEL] Player`, `[L3] Search` on hardware (desktop preview may accept `F` as alias). |
| **G-08** | **Web Companion PIN Security (`walkman-os-mock.html` Scr 8)** | Mock shows a 4-digit PIN (`4829`), whereas Requirements §15.4 mandates a **6-digit** manual PIN + separate `60 s` one-time QR pairing token + session revocation list. | Upgrade Web Companion UI to 6-digit PIN + rotating 60s QR token + Connected Sessions revocation list (Chapter 2 §4.2). |
| **G-09** | **Control Center Completeness (`walkman-os-mock.html` Scr 11)** | Control Center only exposes 4 tiles (`Wi-Fi`, `Bluetooth`, `Display Off`, `Lock`) and omits `Airplane`, `Sleep Timer`, `Web UI`, and `Performance Profile`; `Power` row uses `Sleep` instead of `Suspend`. | Expand to 4–6 tiles per Chapter 3 §2.1 and use exact power-state terminology (`Display Off / Audio-Only` vs. `Suspend`, per Requirements §5.4.1). |
| **G-10** | **Demo Fixtures vs. Real Empty States** | Mock only shows populated demo states; `docs/empty-states.md` §10 lists remaining hardcoded demo strings in `frontend/src/` that must be replaced by real scans + `empty_state_render()`. | Enforce zero fake data across all domains; show exact empty states from Chapter 3 §4.4 only after first scan completes. |
| **G-11** | **Destructive Confirmation Safety** | Mock has no confirmation dialogs for `Delete`, `Format SD`, `Factory Reset`, or `Shutdown`. | Implement standard confirmation modal with default focus **always on `Cancel`** and double-confirmation for `Format SD` and `Factory Reset` (Chapter 3 §4.3). |
