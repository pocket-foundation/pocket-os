# Network Settings — Wi-Fi, Bluetooth, SSH

**Status:** Live spec, implemented. Replaces Ch. 3 §"Category 1: Network" for Wi-Fi, Bluetooth and SSH.
**Code:** `frontend/src/domains/settings/settings_net*.c` (worker-thread jobs, parsed state, dev fake), `settings_wifi*.c`, `settings_osk.c`, `settings_bt.c`, `settings_ssh.c`, `core/kb_signal.c`, `shell/control_center.c`, `shell/shell_chrome.c`, backend `os/board/common/rootfs-overlay/usr/libexec/pocketos/pocket-net` + `pocket-net-event`, boot `etc/init.d/S27pocket-netup`.
**Deviations from the text below:** the password is never on the command line: `wifi-connect <ssid> [hidden]` reads it from stdin. Sleep uses `pocket-net wifi-suspend` (stop daemons, link down, unload the XR829 driver) and `wifi-resume` (reload, wait for `wlan0`, auto-join; run detached by `core/sys_power.c`). Desktop snapshots can show the panels with `POCKET_NET_FAKE=connected|idle|off|nohw|failed` (snapshot mode only).

**Goal:** as simple as a phone. Pick a network, type the password once, and it reconnects on its own from then on.

Problems this fixes:

1. Wi-Fi forgets the network after a reboot (no saved list, nothing joins at boot).
2. Signal is shown as raw dBm, and the device address is hard to find.
3. Turning Wi-Fi on or scanning freezes the UI.

---

## 1. Rules for every network surface

| Rule | Detail |
| :--- | :--- |
| Words we never show | dBm, percent, subnet, gateway, DNS, MAC, channel, band, "ip", "ssid", "psk", "dhcp". Say **network**, **password**, **device address**. |
| Device address | Shown only where the user acts on it: the network detail sheet (§5), the ssh row (§9), the companion screen (§8.4) and settings → connections (§8.5). Digits use `font_draw_tnum()`. |
| Signal | The Wi-Fi fan glyph (dot + three arcs) plus one word (§2). Never a number. |
| Secured network | `ICON_LOCK` 20 px, `muted`, left of the signal glyph. Open networks show no glyph and say `no password` in the sub-line. |
| Copy | Sentence case (AGENTS.md; the examples below are older and lowercase). Network and device names keep their case and are clipped with `font_draw_ellipsis()`. |
| Never block the UI thread | Every `pocket-net` call runs on a worker thread (as `settings_net_refresh_async()` does today). The list stays navigable while a scan or join runs. |
| Focus | One focus at a time: the settings screen under the panel, and the panel under a sheet or dialog, draw inside `kb_focus_suppress(1)` … `(0)`. |

## 2. Signal component

One helper (`kb_wifi()` in `core/kb.h`), used by the list, the detail sheet and the top bar. The glyph is a Wi-Fi fan, a dot with three concentric arcs above it; ascending bars are not used because they read as mobile data. The Control Center tile and the settings rail use the `ICON_WIFI` sprite, which has the same silhouette.

| Level | Word | Rule (dBm, from the backend) | Lit parts (inside out) |
| :---: | :--- | :--- | :---: |
| 4 | `excellent` | ≥ −55 | dot + 3 arcs |
| 3 | `good` | ≥ −67 | dot + 2 arcs |
| 2 | `fair` | ≥ −78 | dot + 1 arc |
| 1 | `weak` | below −78 | dot |
| 0 | (none) | not in range, or on but not connected | none (all unlit) |

- **Hysteresis (3 dB):** a level goes up as soon as the reading reaches the threshold, and goes down only when the reading is 3 dB below it (good → fair at −70, not −67). Signature: `int net_signal_level(int prev_level, int dbm)`. The list keeps `prev_level` per network name; `prev_level = 0` means no history, so plain thresholds apply.
- **Top bar size:** 26 × 20 box. Dot 5 px; arcs 3 px thick with round ends, 2 px apart (radii 6 / 11 / 16), spanning ±42° around vertical.
- **Row size (list, sheet):** the same drawing at 1.3×, in a 34 × 26 box.
- **Colour:** lit = `th->text`, unlit = `th->control`. Never an accent, including for `weak`.
- **Off (top bar only):** the whole fan in `control` with a `muted` diagonal slash (top-left to bottom-right) and a cut-out around it.
- **Connecting:** the fan fills from the inside out, level 1 → 4 in turn, 250 ms a step. In the list row, and in the top bar only while the panel is open or a `pocket-net` job runs (`settings_net_animating()`); otherwise the top bar shows the unlit fan, so the idle 1 fps bar stays still.
- **Source:** the parts are pre-rendered masks from the `SG` table of `docs/pocketos-v3-te-mock.html` (`scripts/gen-icons.py`, `SPRITE_SET_STATUS`), tinted at draw time. Nothing is rasterised per frame.

## 3. Where things live

Settings → `connections` (2026-12-24; it was `connectivity`), in this order:

| Row | Value | `A` |
| :--- | :--- | :--- |
| `wi-fi` | `off` · `not connected` · `connecting…` · network name | opens the wi-fi panel (§4) |
| `bluetooth` | `off` · `on` · device name | opens the bluetooth panel (§10) |
| `device address` | `192.168.1.42` · `not connected` | read-only |
| `remote login (ssh)` *(heading: for computers)* | switch, off | §9 |
| `remote login over usb` | `off` · `waiting for a computer` · `connected` · `ready` · `error` | opens its panel (`docs/ux/usb-debugging.md`) |

`wi-fi rests when the screen is off` (§9.1) is in `battery & sleep`. The line under the list explains the focused row; the exact words are in `settings_rows.c`.

When `pocket-net` is missing (desktop preview, snapshot mode) both values read `unavailable` and `A` shows the toast `only available on the handheld`.

## 4. Wi-Fi panel

Overlay panel, same geometry as today: `kb_panel` at `{112, 96, 800, 556}`. Title `wi-fi` (24 px SemiBold) at the top left. One scrolling list below it: 68 px rows, 76 px pitch, 6 visible, edge scrolling, no wrap.

### 4.1 Row order

| # | Row | Shown when |
| :-: | :--- | :--- |
| 1 | `wi-fi` switch (`kb_toggle`) | always |
| 2 | The network being joined or currently connected | connecting / connected / failed |
| 3 | Saved networks in range, most recently used first | wi-fi on |
| 4 | Other networks in range, strongest first | wi-fi on |
| 5 | Saved networks not in range, most recently used first | wi-fi on |
| 6 | `add network` | wi-fi on |

No section headers; the sub-line carries the state. A network appears once (names are de-duplicated; the strongest reading wins).

### 4.2 Row anatomy

- Left, `x + 42`: name, 22 px SemiBold, `text`. Sub-line under it, 16 px Medium, `muted` (`danger_ink` for a failure).
- Right, ending at `x + w − 42`: signal glyph (34 × 26), and 12 px to its left the lock glyph when secured.
- `add network` has no signal glyph and no lock; sub-line `for a network that hides its name`.

| Row state | Sub-line | Signal glyph |
| :--- | :--- | :--- |
| Connected | `connected · good` (signal word) | level |
| Connecting | `connecting…` | animated |
| Failed, wrong password | `wrong password` | level |
| Failed, can't reach | `couldn't connect` | level |
| Failed, no address | `no device address` | level |
| Saved, in range | `saved · good` | level |
| Saved, auto-join off | `saved · won't join on its own` | level |
| Saved, not in range | `saved · not in range` | 0 lit |
| Other, secured | `good` | level |
| Other, open | `good · no password` | level |
| Other, unsupported sign-in (`EAP`) | `not supported` | level |

### 4.3 Screen states

| State | What the panel shows |
| :--- | :--- |
| **Wi-Fi off** | Switch row (off) only. Centred below, 22 px `muted`: `wi-fi is off`, and 18 px: `turn it on to see networks.` |
| **Turning on** | Switch row with the toggle on and value `turning on…`; centred `looking for networks…`. |
| **On, not connected** | Full list. If the first scan is still running: centred `looking for networks…`. If it found nothing and nothing is saved: `no networks found` / `move closer to your router, then press x.` The `add network` row stays. |
| **Connecting** | Target network moves to row 2 with `connecting…`. Focus stays on it. The rest of the list stays usable. |
| **Connected** | Row 2 shows `connected · <word>`. Toast `connected to <name>` (name cut to 24 characters), only for a join the user started. |
| **Failed** | See §4.4. |
| **No adapter** | No switch. Centred `wi-fi isn't available on this device.` Only `B` works. |

Refresh while the panel is open: status every 3 s, scan every 10 s (paused while the keyboard, a sheet or a dialog is open, and while connecting). A rescan must not move focus: focus follows the network name, not the row index.

### 4.4 Failure messages

| Backend `result` | What the user sees | Then |
| :--- | :--- | :--- |
| `wrong_password` | Keyboard reopens with the typed password kept. Line under the field, 18 px `danger_ink`: `wrong password. check it and try again.` | User edits and joins again, or `B` to cancel. For a saved network that fails at auto-join, the row shows `wrong password` and `A` opens the keyboard. |
| `unreachable` | Error toast: `couldn't reach the network. move closer and try again.` Row: `couldn't connect`. | `A` on the row tries again (no keyboard if the password was not the problem). |
| `no_address` | Error toast: `joined, but got no device address. restart the router.` Row: `no device address`. | `A` tries again. |
| `unsupported` | Info toast: `PocketOS can't join this kind of network.` | none |
| `no_hardware` | Error toast: `wi-fi isn't available on this device.` | none |
| `cancelled` | No toast. Row returns to its previous state. | none |

A failed first-time join is **not** saved. A failed row state clears on the next join attempt, on rescan with `X`, or when the panel closes. Toasts are one line, at most 60 characters.

### 4.5 Buttons and hint bar

| Focus | `A` | `Y` | `X` | `B` | Hint bar |
| :--- | :--- | :--- | :--- | :--- | :--- |
| Switch row | turn on / off | none | none | close | `[A] turn on  [B] close` or `[A] turn off  [B] close` |
| Connected network | open details (§5) | open details | scan again | close | `[A] details  [X] scan again  [B] close` |
| Connecting network | none | none | none | cancel the join | `[B] cancel` |
| Saved, in range | join | open details | scan again | close | `[A] join  [Y] options  [X] scan again  [B] close` |
| Saved, not in range | open details | open details | scan again | close | `[A] options  [X] scan again  [B] close` |
| Other network | join (keyboard if secured) | none | scan again | close | `[A] join  [X] scan again  [B] close` |
| `add network` | start §7 | none | scan again | close | `[A] add  [X] scan again  [B] close` |

- `Up` / `Down` move one row; `L2` / `R2` move five. `Left` / `Right` do nothing.
- `X` shows the toast `looking for networks…` and keeps the old list on screen until the new one arrives.
- `MENU` closes the panel and opens the Control Center, as on any screen.
- Code mapping: `A` = `ACT_CONFIRM`, `B` = `ACT_BACK`, `X` = `ACT_CTX`, `Y` = `ACT_SEC`.

**Opening focus:** the connected network if there is one; else the first network row; else the switch.

**Turning wi-fi off** while connected needs no confirm. Toast: `wi-fi off`. Saved networks are kept. Turning it on: toast `wi-fi on`, then auto-join runs.

## 5. Network detail sheet

Opens over the wi-fi panel for the connected network or any saved network. `kb_panel` at `{232, 190, 560, 368}`.

| # | Element | Focusable | Content |
| :-: | :--- | :-: | :--- |
| 1 | Header | no | Name, 24 px SemiBold. Right: lock glyph + signal glyph. |
| 2 | Status line | no | 18 px `muted`: `connected · good · 2 h 14 min` · `connected · no internet` · `connected · router not answering` · `reconnecting · lost contact with the router` · `saved · in range` · `saved · not in range` |
| 3 | `device address` | no | Label 18 px `muted` left, value 22 px tabular right, for example `192.168.1.42`. Shown only when connected. While the address is pending: `getting one…` |
| 3b | `last drop` | no | Same style as row 3, below it, when connected and the link dropped unasked this boot: `11:31 · lost contact with the router` (time in the clock's format, cause from the 802.11 reason). The sheet grows by 40 px (44 in Console UI). Details are in the journal (`docs/wifi-diagnostics.md`). |
| 4 | `auto-join` | yes | `kb_toggle`. Sub-line: `join this network whenever it's in range` |
| 5 | `forget this network` | yes | Row label in `danger_ink`. Never the opening focus. |

- Opening focus: `auto-join`. `Up` / `Down` move between rows 4 and 5, clamped.
- `A` on `auto-join` flips it at once (`wifi-autojoin`). Toast: `auto-join on` / `auto-join off`. Turning it off does not disconnect.
- `A` on `forget this network` opens the confirm dialog (§6).
- `B` closes the sheet and returns focus to the same row.
- Hint bar: `[A] change  [B] back` on row 4, `[A] forget  [B] back` on row 5.

## 6. Forget network

Confirm dialog (`kb_panel`, `{262, 264, 500, 240}`) over the sheet:

- Title, 24 px: `forget "<name>"?`
- Body, 18 px `muted`, two lines: `PocketOS will stop joining this network.` / `you'll need the password to join it again.`
- Keys: `cancel` (`KEY_MOD`, opening focus) and `forget` (`danger` key). `Left` / `Right` move between them.
- Hint bar: `[A] choose  [B] cancel`.

On `forget`: run `wifi-forget`, close the dialog and the sheet, toast `forgot <name>`. If it was the connected network it disconnects, and the next saved network in range is joined. Focus lands on the row now at that position.

## 7. Password keyboard and adding a network

### 7.1 Layout

Replaces the panel content (same `{112, 96, 800, 556}` panel):

- Title, 24 px, `y + 36`: `password for <name>`.
- Field, `{x + 28, y + 66, 744, 52}`: the password, 22 px. Placeholder `enter password` (`muted`). Right end of the field, 16 px `muted` tabular: the character count (`12`).
- Message line, `y + 126`, 18 px: empty, or a hint or error (§7.3).
- Character grid: 4 rows × 10 keys, 70 × 68, 75 px column pitch and 78 px row pitch, from `y + 144`.
- Function row: 6 keys, 120 × 68, 125 px pitch, at `y + 456`: `shift` · `#+=` · `space` · `delete` · `show` · `join`. `join` is the only `KEY_PRI`; the others are `KEY_MOD`.

| Layer | Row 1 | Row 2 | Row 3 | Row 4 |
| :--- | :--- | :--- | :--- | :--- |
| letters | `1 2 3 4 5 6 7 8 9 0` | `q w e r t y u i o p` | `a s d f g h j k l -` | `z x c v b n m . _ @` |
| shift | same | `Q W E R T Y U I O P` | `A S D F G H J K L -` | `Z X C V B N M . _ @` |
| symbols | same | `! " # $ % & ' ( ) *` | `+ , / : ; < = > ? [` | `` \ ] ^ ` { \| } ~ - _ `` |

Every printable ASCII character is reachable. On the symbols layer the `#+=` key reads `abc`. `shift` shows a lit `kb_led` while active and stays on until pressed again.

### 7.2 Show / hide password

- Default: hidden. Each character is a `•`; the last one typed shows for 1.5 s.
- The `show` key reveals the whole password and its label becomes `hide`. The choice lasts until the panel closes.
- The network-name step (§7.4) is never masked and has no `show` key (5 function keys, 145 px wide).

### 7.3 Buttons

| Button | Action |
| :--- | :--- |
| D-pad | Move between keys. Wraps left / right and up / down. The function row maps to the nearest column. |
| `A` | Press the focused key |
| `X` | Delete one character (same as the `delete` key) |
| `Y` | Shift on / off |
| `L1` / `R1` | Switch between letters and symbols |
| `START` | Join (same as the `join` key) |
| `B` | Cancel, back to the list. The typed text is dropped. |

Hint bar: `[A] type  [X] delete  [Y] shift  [L1 R1] symbols  [START] join  [B] cancel`

Opening focus: `q`. Limits: 8 to 63 characters. `join` with fewer than 8 does nothing except set the message line to `passwords have at least 8 characters.` (`muted`). At 63 further keys are ignored. After `join` the panel returns to the list in the connecting state.

### 7.4 Add network (hidden name)

1. `add network` opens the keyboard with the title `network name`, placeholder `enter the network's name`, and `next` in place of `join`. Limit 1 to 32 characters. Hint bar says `[START] next`.
2. `next` opens the password keyboard (§7.1) with the message line `leave empty if the network has no password.` Here `join` accepts 0 or 8–63 characters.
3. `join` runs `wifi-connect` with the hidden flag. `B` on step 2 returns to step 1 with the name kept.

Failure with a hidden name: `unreachable` uses the toast `couldn't find that network. check the name and try again.`

## 8. Outside the panel

### 8.1 Top bar (`shell_chrome.c`)

The 26 × 20 Wi-Fi fan (§2), between the clock and the battery.

| State | Glyph |
| :--- | :--- |
| No adapter | nothing |
| Wi-fi off | unlit fan with a slash |
| On, not connected | unlit fan (`control`) |
| Connecting / reconnecting | fan filling from the inside out while a join runs or the panel is open, else unlit |
| Connected | dot and arcs lit for the level (`text`), with hysteresis (also when there is no internet: the words say it, §8.2) |

Polling: keep the cheap `sys_hw_wifi_state()` check every 5 s; only while it reports up (and frames run, so never with the screen off), read wlan0's signal every 15 s for the top-bar bars in-process, no `pocket-net` spawn: `SIGNAL_POLL` on wpa_supplicant's control socket `/var/run/wpa_supplicant/wlan0` (a UNIX datagram client bound at `/tmp/pocketos-ui-wpa-<pid>`, 200 ms timeout, removed after each read; `RSSI=` line), else `/proc/net/wireless` (absent on the vendor 4.9 kernel). A full `wifi-status` runs only when neither has a reading, on a link change, or every 3 s while the Wi-Fi panel is open. The UI log names the source once per change (`[PocketOS] wi-fi signal: wpa_supplicant socket (-59 dBm)`). The page itself redraws at full rate only while a job runs or a join is in progress.

### 8.2 Control Center tile (`control_center.c`)

| State | Sub-line | LED |
| :--- | :--- | :-: |
| Off | `off` | off |
| Turning on / off | `…` | as before |
| On, not connected | `not connected` | on |
| Connecting | `connecting…` | on |
| Reconnecting (an unasked drop < 2 min ago, rejoin running) | `reconnecting…` | on |
| Connected | network name (ellipsis) | on |
| Connected, no internet (`wifi-status` `inet=` not `ok`) | `<name> · no internet` | on |
| No backend | `unavailable` | none |

- `A` toggles wi-fi (unchanged). `X` closes the Control Center and opens settings → connections → wi-fi panel.
- Status strip, centre text: `wi-fi excellent` / `good` / `fair` / `weak`, or `wi-fi · no internet`, `wi-fi reconnecting`, `wi-fi not connected`, `wi-fi off`, `no wi-fi`. Replaces `wi-fi up` / `wi-fi down` / `no wi-fi adapter`.
- The bluetooth tile follows the same table with the device name.

### 8.3 Home

Home adds no network row. The top-bar Wi-Fi glyph is the only standing indicator. Toasts, on any screen:

| Event | Toast |
| :--- | :--- |
| Auto-join at boot or when back in range | none (the glyph lights up) |
| A drop nobody asked for (`reconnecting`) | `wi-fi dropped · reconnecting…` (plain style) |
| The link is back after that toast | `wi-fi back` |
| Connection lost for another reason while ssh or the companion is on | `wi-fi disconnected` |
| A saved network rejects its password at auto-join | `"<name>" needs its password again` (once per boot) |

### 8.4 Companion screen (`domains/files/files_net.c`)

- Connected: line above the address, 18 px `muted`: `on a phone or computer on the same wi-fi, open:` then `http://192.168.1.42:8080` (28 px tabular, unchanged).
- Not connected: `connect to wi-fi first` and `settings → connections → wi-fi`. No address is drawn.
- The address updates within 3 s when the network changes.

### 8.5 Device address

A read-only row in settings → connections: `192.168.1.42`, or `not connected`.

## 9. Remote login (ssh) row

A switch in settings → connections. Off by default; the choice survives reboots (`.pocketos/ssh-enabled`, unchanged).

| State | Line under the list |
| :--- | :--- |
| Off | `for computers on the same wi-fi. leave it off if you're not sure.` |
| On, connected | `on a computer, type: ssh root@192.168.1.42 and the password h7mp3xqd9k` (this handheld's own, `pocket-login-pass`) |
| On, not connected | `on, but it needs wi-fi. connect first.` |

**Login user name** (`root`, only shown) and **Login password** (rows below, user decision 2026-12-26): shows this handheld's password for both kinds of remote login; `A` opens the keyboard for another one (8 to 63 characters, no spaces). `settings_ssh.c`, `pocket-login-pass`.

Toasts: `remote login on: root@192.168.1.42` · `remote login on. connect to wi-fi to use it.` · `remote login off` · `remote login couldn't start` (error) · `only available on the handheld` (desktop).

The line follows the address within 3 s. Turning wi-fi off does not turn ssh off.

## 9.1 Wi-fi rests when the screen is off

A switch in settings → battery & sleep (`settings.conf` key `wifi_ps`, default `1`), the master switch: off = power save never engages. On, it lets the radio doze while the screen is off (idle screen off or the power key's display off) and only then: D24 (2026-12-13, power save with the screen on after 30 s without network activity) was reverted on 2026-12-18 by user decision, because the XR829's beacon-loss drops were reported while it dozed with the screen on (`docs/wifi-diagnostics.md` §3). Policy owner: `frontend/src/core/net_power.c`, called every frame from `main_idle.c`, acting on edges only.

Radio power save is **on** only when all of these hold, otherwise it is **off**:

1. `wi-fi rests when the screen is off` is on;
2. the screen is off;
3. the Web Companion reports no operation in progress (STATUS `busy`, see `docs/web-companion.md` "device power": an open request or download stream, an upload, or a non-polling API call in the last 30 s);
4. no ssh session is connected (an established TCP connection on local port 22 in `/proc/net/tcp`/`tcp6`, read on each screen edge, then every 30 s while the screen is on or a session holds power save off);
5. no update download / install / backup (`settings_sys_busy`, `settings_update_background`), artwork scrape (`art_job_running`), PortMaster install (`pm_install_running`) or Files copy / move (`files_transfer_busy`) runs.

Any activity turns it off at once; it never scans. The UI applies a change with one detached `pocket-net wifi-powersave on|off`; nothing is polled for it. While power save is on and the companion becomes busy, the UI's 3 s companion STATUS poll turns it off again. A new ssh login while power save is on with the screen off is not detected until the next edge (press a button: the screen-on edge looks again). Suspend unloads the driver anyway; the wake comes back with power save off.

No toast, no top-bar glyph: the row is the whole UI. The Web Companion shows `screen off · power saving` in its status band while it is engaged.

## 10. Bluetooth (same pattern, brief)

Panel `bluetooth`, same geometry and list rules as §4. No signal glyph.

| # | Row | Sub-line | `A` | `Y` |
| :-: | :--- | :--- | :--- | :--- |
| 1 | `bluetooth` switch | none | on / off | none |
| 2 | Paired devices, connected first | `connected` · `paired` · `connecting…` · `couldn't connect` | connect / disconnect | options sheet |
| 3 | Nearby devices | `not paired` | pair and connect | none |

- States: off → `bluetooth is off` / `turn it on to see devices.`; scanning → `looking for devices…`; none → `no devices found` / `put your device in pairing mode, then press x.`
- Options sheet: header (device name), status line, one row `forget this device` → confirm `forget "<name>"?` / `you'll need to pair it again.` → toast `forgot <name>`.
- Toasts: `connected to <name>` · `disconnected from <name>` · `couldn't pair. put the device in pairing mode and try again.` (error) · `bluetooth on` · `bluetooth off`.
- Hint bar: `[A] connect` / `disconnect` / `pair`, `[Y] options` (paired only), `[X] scan again`, `[B] close`.
- Audio sinks: once connected, system audio plays on them (`docs/bluetooth-audio.md`); the panel header shows `audio: <device>` and the row reads `connected, playing audio`.
- Paired devices reconnect on their own (BlueZ `trust`, already done by `bt-pair`). Never show the hardware address.
- Backend additions: `bt-paired` (`mac|connected 0/1[:icon]|name`; the optional BlueZ `Icon:` class such as `audio-headphones` or `input-gaming` picks the row icon), `bt-connect <mac>`, `bt-disconnect <mac>`, `bt-forget <mac>`; `bt-scan` excludes paired devices.

## 11. Backend contract (`pocket-net`)

### 11.1 Storage

`/mnt/SD1/.pocketos/wifi/` on the ROMS partition, so it survives OTA updates and slot switches:

| File | Content |
| :--- | :--- |
| `networks` | One saved network per line: `seq|autojoin|hidden|key|ssid_hex` |
| `off` | Empty flag file. Present = the user turned wi-fi off. Absent = on (default). |
| `mac` | This device's wi-fi MAC, `02:xx:xx:xx:xx:xx` (locally administered). The XR829 has no factory MAC and xradio picks a random one at every driver load (boot and every wake), so each one took a new DHCP lease and could drain a router's pool. `pocket-net` makes it once and sets it before every link up. Deleting it gives the device a new identity on the next radio start. |

- `seq`: integer, set to (highest seq + 1) each time the network connects. Highest = most recently used. A counter, not a time, because the clock is wrong until NTP runs.
- `autojoin`, `hidden`: `0` or `1`.
- `key`: the 64-hex-digit WPA PSK from `wpa_passphrase` (as today), or `NONE` for an open network. **The typed password is never written anywhere**, including `wifi.log`.
- `ssid_hex`: the name as hex (as today), so any character is safe.
- Writes are atomic: write `networks.tmp`, `sync`, `mv`. At most 32 entries; the lowest `seq` is dropped beyond that.
- Limit, stated honestly: exFAT has no file permissions, and the PSK still lets a device join that one network. Someone with the SD card cannot read the password itself.
- **Migration:** if `networks` is missing and the old `.pocketos/wpa_supplicant.conf` exists, import its one network (`seq=1`, `autojoin=1`), then delete the old file.

`wpa_supplicant.conf` is generated from `networks` into `/var/run/pocketos-wpa.conf` (tmpfs, mode 600) each time the daemon starts: one `network={}` block per entry with `ssid=<hex>`, `scan_ssid=<hidden>`, the key lines used today, `priority=<rank by seq>`, and `disabled=1` when `autojoin=0`.

### 11.2 Runtime model

One long-running `wpa_supplicant` holds every saved network. It picks the highest-priority one in range and rejoins by itself, which gives auto-join at boot and when back in range.

- `udhcpc -i wlan0 -b -p /var/run/udhcpc.wlan0.pid` stays running.
- `wpa_cli -B -a /usr/libexec/pocketos/pocket-net-event` reacts to events:
  - `CONNECTED`: signal `udhcpc` to renew, `pocket-net wifi-ps-apply` (power save as recorded in `/run/pocketos/wifi-ps-desired`, off when absent), start `ntpd -q` in the background, bump the network's `seq`, record `/run/pocketos/wifi-since` (uptime), `wifi-cur-hex` (the network) and end a relink still watching; journal `connected bssid=… after N s down rssi=… ps=…`.
  - `DISCONNECTED`: read the 802.11 reason from the supplicant's log line, journal `DISCONNECTED reason=<code> local=<0/1> (<words>) after N s connected ps=<on/off> kernel: <CQM / deauth lines>`, and unless it was asked for (`wifi/off`, suspend, a user join) record `/run/pocketos/wifi-down` and `wifi-last-drop` (`<epoch>|<code>|<words>`, shown in the detail sheet); then release the lease, flush the address, and start `pocket-net wifi-relink` in the background (below).
  - udhcpc `bound` / `renew` (hook `default.script.d/60-pocket-inet`): `pocket-net wifi-inet-check` in the background (below).
  - `CTRL-EVENT-SSID-TEMP-DISABLED … reason=WRONG_KEY`: write `ssid_hex` to `/run/pocketos/wifi-fail`.

**Fast rejoin after a dropped link (`wifi-relink`).** The XR829 drops the AP on beacon loss (`[CQM] BSS lost, Beacon miss=50` → `Connection to AP … lost` in dmesg, a few times an hour), and mac80211 reports it as a locally generated deauth, so wpa_supplicant skips its same-BSS fast reconnect and fell back to its 5 s rescan cycle: measured ~27–40 s to rejoin. `wifi-relink` asks it to rejoin (`wpa_cli reassociate`, which scans and joins the best enabled saved network) at 1, 3, 6, 10, 15, 20 and 30 s after the drop (after `bssid_ignore clear`: the drop counts as a failure against what is usually the only AP), then leaves it to wpa_supplicant. It acts only when `wpa_state` is `DISCONNECTED` / `INACTIVE`, or `SCANNING` while the lost AP (`/run/pocketos/wifi-bssid`, written on `CONNECTED`) is in the supplicant's scan table from the last 5 s yet not joined; never while joining or associated (no scan while associated). Each check logs the state and whether the lost AP was heard (`wpa_cli bss`, no new scan), which tells a deaf radio from a supplicant that does not rejoin. It does nothing, or stops, when Wi-Fi is off (`wifi/off`), the device is suspending (`/run/pocketos/wifi-suspended`), a user join runs (`wifi-connect`), no saved network is enabled (all disabled or `TEMP-DISABLED`, e.g. a wrong password), or the supplicant is gone. One loop at a time (`/run/pocketos/wifi-relink.pid`; `stop_daemons` or the next `CONNECTED` ends it), at most 7 requests per drop, so no reconnect storm.

**Slow phase (safety net).** If the link is not back after the fast phase, `wifi-relink` keeps watching (the supplicant's control socket, every 5 s, no airtime) and acts only on a specific fault, once per backoff step (1, 2, 4, 8, then every 15 min): the supplicant is gone → start the daemons again; `wlan0` is gone or `INTERFACE_DISABLED`, or two looks in a row find no network at all in the scan table (a deaf radio, not a missing router) → reload the driver (`rmmod`/`modprobe`, as suspend does; at most every 30 min). A router that is off or out of range costs nothing: the supplicant rejoins when it is back. Every escalation is journaled.

**Connectivity check (`wifi-inet-check`).** After each DHCP `bound`/`renew`, and when `wifi-status` finds the last result older than 60 s while the UI is reading it (never on a timer): gateway by ARP (`arping`, every router answers it) with ping as a fallback, internet by ICMP to `1.1.1.1`/`8.8.8.8` or a name resolved through the router. Result in `/run/pocketos/wifi-inet`: `ok`, `no_dns`, `no_internet`, `no_gateway`. An external failure only changes the words in the UI. A dead data path does more: `no_gateway` on three tries over ~40 s while `COMPLETED` → one `wpa_cli reassociate`, at most every 10 min, journaled.

**Journal.** `.pocketos/logs/wifi-events.log` on the ROMS partition (survives reboots; trimmed at 64 KiB): one line per connect, drop, relink failure or escalation, and connectivity change. `pocket-netdiag` adds a layered monitor for investigations: `docs/wifi-diagnostics.md`.

The generated config sets `ap_scan=1` and never `bgscan` (a background scan while associated is what drops the XR829's link). The `autoscan` modules are not built into the image's wpa_supplicant, and `disassoc_low_ack` (0) only applies to AP mode; the beacon-loss threshold (50 beacons) is in the XR829 firmware and not tunable from Linux (the `xradio_mac` probe parameters apply only to mac80211's own beacon-loss probing, which the driver bypasses).

Logs (tmpfs, each trimmed to its newest 48 KiB when it passes 128 KiB): `/var/log/pocketos-wifi.log` gets `[link]` lines (`link lost`, `rejoin request N at T s`, `rejoined after T s`, `connected (<bssid>)`, or why it stopped); `/var/log/wpa_supplicant.log` is wpa_supplicant's own info-level log (`-t -f`: timestamps, `CTRL-EVENT-DISCONNECTED reason=…`, `Trying to associate`, `CTRL-EVENT-CONNECTED`).

### 11.3 Subcommands

All print `key=value` or `|`-separated lines on stdout, exit 0 on success. **The network name is always the last field**, because names may contain `|`.

| Command | Behaviour and output |
| :--- | :--- |
| `wifi-status` | `enabled=0/1` · `state=off/idle/connecting/reconnecting/connected/failed` · `ssid=` · `signal=<dBm integer, empty unless connected>` · `ip=` · `saved=0/1` · `autojoin=0/1` · `reason=` (`wrong_password`, `unreachable`, `no_address`, when failed) · `since=<seconds connected>` · `inet=ok/no_dns/no_internet/no_gateway` (empty until checked) · `drop=<epoch>|<802.11 reason>|<words>` (last unasked drop this boot). `connected` requires an address; `reconnecting` = an unasked drop less than 2 min ago that is not back (later `idle`, the supplicant still rejoins on its own). `ssid=` stays the last line. Must return within 300 ms (a stale connectivity check starts detached). |
| `wifi-scan` | Unchanged lines `ssid|dBm|sec`; the UI splits at the **last two** `|`. `dBm` becomes an integer. `sec` gains `EAP` (shown as not supported). Limit raised to 24, strongest first. |
| `wifi-saved` | One line per saved network, highest `seq` first: `autojoin|hidden|sec|ssid` (`sec` = `PSK` / `OPEN`). |
| `wifi-connect <ssid> [hidden]` (password on stdin) | Adds the network to the running daemon (`wpa_cli add_network` / `select_network`), waits up to 20 s for the handshake and 30 s for an address (udhcpc runs `-t 4 -T 2 -A 2`: a short retry cycle; a failure logs udhcpc's syslog lines to `wifi.log`). On success: saves it (`autojoin=1`, new `seq`), re-enables the other saved networks, prints `result=ok`. On failure: removes it (a network that was already saved keeps its old entry), re-enables the others, prints `result=<reason>` from §4.4, exits 1. An already-saved network with no password argument reuses the stored key. |
| `wifi-cancel` | Aborts a running `wifi-connect`, which then prints `result=cancelled`. |
| `wifi-forget <ssid>` | Removes the entry and the live network; disconnects if it was the current one. Idempotent. |
| `wifi-autojoin <ssid> on\|off` | Sets the flag and enables or disables the live network. Does not disconnect. |
| `wifi-autoconnect` | Boot and wake entry point. Exits at once if `wifi/off` exists, there is no `wlan0`, or no saved network has `autojoin=1`. Otherwise generates the config and starts the three daemons in §11.2. Never waits for a connection. Safe to run twice. |
| `wifi-toggle on\|off` | `off`: create `wifi/off`, stop the daemons, link down. `on`: delete the flag, link up, run `wifi-autoconnect`. |
| `wifi-powersave on\|off` | Records the wish in `/run/pocketos/wifi-ps-desired` and applies it with `iw dev wlan0 set power_save` (serialised by a small lock; the UI starts it detached). The only place that runs `iw … power_save`: `start_daemons`, a finished `wifi-connect` and `CONNECTED` (`wifi-ps-apply`) re-apply the recorded wish, so a rejoin while the screen is off keeps it. `wifi-suspend` deletes the file (the wake has the screen on). Prints `result=ok`. |
| `wifi-relink` | Run by `pocket-net-event` on `DISCONNECTED`, in the background: fast rejoin with a short backoff, then the slow phase (§11.2). Prints nothing. |
| `wifi-inet-check` | Run by the udhcpc hook and a stale `wifi-status`: layered connectivity check (§11.2). Prints nothing. |
| `ssh-status`, `ssh-toggle` | Unchanged. The UI turns the `ip=` field into the copy in §9. |

`wifi-connect` when no daemon is running starts one first (the first network on a fresh device). `.pocketos/wifi.log` keeps the last attempt, as today.

### 11.4 Boot behaviour

New init script `S27pocket-netup` in `rootfs-overlay/etc/init.d/`:

| Order | Script | Why |
| :--- | :--- | :--- |
| `S06pocket-growroms` | mounts `/mnt/SD1` | the saved list lives there |
| `S25pocket-wifi` | loads the XR829 driver, writes `/run/pocketos/wifi` | `wlan0` must exist |
| **`S27pocket-netup`** | `start`: `/usr/libexec/pocketos/pocket-net wifi-autoconnect >/dev/null 2>&1 &` | joins in the background |
| `S30pocket-webd`, `S50dropbear`, `S99pocketos-ui` | unchanged | must not wait for wi-fi |

- **Non-blocking:** `start` returns at once; boot time to the Home screen does not change with or without a network in range. The top-bar glyph lights up when the join finishes.
- `stop`: kill `wpa_cli`, `udhcpc`, `wpa_supplicant` (before `S25pocket-wifi stop` unloads the driver).
- **Wake from sleep:** the resume path that reloads the driver (`sys_hw`) runs `pocket-net wifi-autoconnect` afterwards.
- If `/run/pocketos/wifi` is `0` or `/mnt/SD1` is not mounted, the script exits 0 and logs one line to `/var/log/pocketos-wifi.log`.

## 12. Implementation notes

- `settings_net.c` is at 362 of 400 lines. Split into `settings_wifi.c` (list and states), `settings_wifi_sheet.c` (detail sheet, forget dialog), `settings_osk.c` (keyboard), `settings_bt.c`, and keep `settings_net.c` for status and worker threads. Add each file to `SRCS` in `frontend/Makefile`.
- The signal helper and the glyph drawing belong in `core/` (`net_signal_level()` and `kb_wifi()` in `core/kb.h`) because the shell and settings both use them.
- Snapshot mode (`dev_snapshot_active()`): no `pocket-net` calls and no writes; rows read `unavailable`.
- Replace the raw `"[A] Type  [X] Delete …"` strings in `settings_net_hint()` with the lowercase hint strings in this spec; they render through `shell_draw_hints()`.
- Run `./scripts/check-architecture.sh` after each step.

## 13. Acceptance checks

1. Join a secured network, reboot: the device is connected again within about 15 s of Home appearing, with no input.
2. Save two networks, walk out of range of one and into the other: it switches without input.
3. Type a wrong password: the keyboard reopens with the text kept and the wrong-password line; nothing is saved.
4. Forget the connected network: it disconnects and does not rejoin after a reboot.
5. `grep -ri` of the SD card for the typed password finds nothing.
6. No screen shows dBm, a percentage, or the word "ip".
7. Turn wi-fi off, reboot: it is still off, and the saved networks are still listed after turning it on.
8. With ssh on, the ssh row and settings → connections show the same device address as the companion screen.
