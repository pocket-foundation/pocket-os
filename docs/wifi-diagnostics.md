# Wi-Fi diagnostics and drop investigation

How to find out why the handheld's Wi-Fi dropped, and what the 2026-12-18
investigation found. Contract for the network stack itself:
`docs/ux/network-settings.md` §11. Hardware: `docs/brick-pro-hardware.md`.

## 1. The stack, in one table

| Layer | What runs | Where |
| :--- | :--- | :--- |
| Radio | XR829 (SDIO, 2.4 GHz only, HT20/HT40), vendor `xradio_mac` / `xradio_core` / `xradio_wlan` (`XR_V02.16.93`), firmware `XR_C09.08.52.73_DBG` (`/lib/firmware/*xr829*`) | `os/package/brick-pro-vendor`, loaded by `S25pocket-wifi` |
| Kernel | vendor Linux 4.9.191, mac80211 / cfg80211 with `CONFIG_CFG80211_DEFAULT_PS=y` (every driver load starts with power save **on** until `pocket-net` applies the wish) | |
| Association | one `wpa_supplicant` v2.10 (`-D nl80211`, `ap_scan=1`, no `bgscan`) | `pocket-net` `start_daemons` |
| Events | `wpa_cli -a pocket-net-event` (CONNECTED / DISCONNECTED) | `pocket-net-event` |
| Address | BusyBox `udhcpc -b -t 4 -T 2 -A 2`, hooks in `/usr/share/udhcpc/default.script.d/` | |
| Rejoin | `pocket-net wifi-relink` (fast phase 30 s, then the slow phase) | `pocket-net` |
| Power save | UI policy `core/net_power.c` → `pocket-net wifi-powersave on\|off` → `iw dev wlan0 set power_save` | |

Nothing else manages `wlan0`: no NetworkManager, ConnMan or iwd, no second
DHCP client (`pocket-usbnet`'s DHCP server is bound to `usb0` with
`SO_BINDTODEVICE`). Suspend unloads the driver (`wifi-suspend`) and the wake
reloads it (`wifi-resume`): a drop across sleep is by design.

## 2. Tools

### 2.1 Journal (always on, events only)

`<ROMS>/.pocketos/logs/wifi-events.log`, written by `pocket-net-event`,
`wifi-relink` and `wifi-inet-check` on events only (a few lines a day),
trimmed at 64 KiB. It survives reboots, unlike `/var/log` (tmpfs).

```
2026-12-18 11:31:13 DISCONNECTED reason=4 local=1 (lost contact with the router) after 12322 s connected ps=on kernel: [CQM] BSS lost, Beacon miss=50;
2026-12-18 11:31:16 connected bssid=24:c0:13:11:7c:02 after 3 s down rssi=-58 ps=on
2026-12-18 12:02:40 inet-check: no_internet (was ok)
```

- `reason` is the IEEE 802.11 reason code, `local=1` means this side ended the
  link. `reason=4 local=1` is mac80211's beacon / probe loss: the radio stopped
  hearing the AP. `reason=15`/`16` are handshake timeouts (password change, a
  group-key renewal the radio missed). `local=0` reasons come from the router.
  Drops that were asked for (Wi-Fi off, suspend, a user join) say `(asked)`.
- `ps=` is the radio power save state at that moment: the first thing to check.
- `kernel:` quotes the driver's last CQM / deauth lines.

### 2.2 `pocket-netdiag` (on demand)

`/usr/libexec/pocketos/pocket-netdiag`, over ssh. It runs only when started
(no background polling otherwise) and logs to
`<ROMS>/.pocketos/logs/netdiag.log` (trimmed at 2 MiB).

| Command | Does |
| :--- | :--- |
| `start [interval [ping_every]]` | Layered monitor: every `interval` s (default 5) the association state, BSSID and address from the supplicant socket (no airtime); every `ping_every` s (default = interval) the gateway and `1.1.1.1` by ping (a failure is confirmed once, 1 s later: one lost ping under load is queueing), DNS every 30 s. A line on every change of `assoc ip gw inet dns`, with how long the previous state lasted; a `beat` line every 60 s with RSSI, bitrates, packet / error / IRQ deltas and the firmware's beacon counters (`beacons+N missed+N ackfail+N txfail+N`, debugfs, mounted on start); kernel messages (xradio / wlan / cfg80211) and wpa_supplicant events as they arrive. |
| `stop` | Ends all three readers. |
| `status` | Running or not, last lines. |
| `report` | State changes, supplicant disconnect reasons, driver warnings counted by kind. |
| `snapshot` | One-shot dump for a bug report: every layer, `wpa_cli status` / `signal_poll`, `iw link`, power save, routes, resolver, counters, IRQs, firmware counters, recent link / supplicant / kernel lines. |

Use `start 3 120` to watch an idle device: pings keep a dozing radio awake, so
sparse pings show what the radio does on its own.

The firmware counters (`/sys/kernel/debug/ieee80211/phy0/xradio/counters`)
**clear on every read**: each read is the count since the previous one, so do
not read them by hand while the monitor runs. `bh_stat` (driver) is
cumulative per driver load; `rx_miss` counts `[BH_WRN] miss interrupt!`.

### 2.3 Reading a drop

1. Journal: the `DISCONNECTED` line gives the reason, `local`, `ps` and the
   kernel cause. `reason=4 local=1` with `[CQM] BSS lost` = beacon loss.
2. If `netdiag` ran: the `beat` lines before it show whether beacons were
   being missed (`missed+` per minute; ~5 % of the AP's ~586 per minute is this
   unit's normal on a busy 2.4 GHz channel), and whether RSSI fell.
3. A layer that broke without a `DISCONNECTED` (`assoc=COMPLETED`, `gw=DOWN`)
   is a dead data path: `wifi-inet-check` reassociates after ~40 s of that.
4. `inet=DOWN` / `dns=DOWN` with `gw=up` is the router's upstream, not the
   handheld: nothing on the device restarts for it.

## 3. Investigation 2026-12-18

**Result: the reported drops were not reproduced.** Device on `WoofNanny`
(2.4 GHz ch 6, WPA2-PSK, TKIP group cipher), RSSI -48 to -68 dBm.

| Run | Radio power save | Duration | Unasked drops |
| :--- | :-: | :-- | :-: |
| Boot 08:04 to 11:15 (user's setting `wifi_ps=0`), incl. 2 × 300 MB LAN downloads, a Java port, UI restarts | off | ~3 h 10 min | 0 |
| A/B, 10-min phases, screen on, port traffic and idle | on / off | 28 / 10 min | 0 |
| Soak, idle and port traffic | on | 14 min (cut short: device powered off) | 0 |

Evidence gathered:
- Beacons: the firmware misses ~5 % of the AP's beacons under traffic either
  way; idle with power save on it was 31–69 per minute (5–11 %), idle with it
  off 22–30. A `[CQM] BSS lost` needs 50 in a row: never seen today.
- One firmware error, `[WSM_ERR] [FW-DEBUG] DbgId = 10`, 36 s after power save
  was turned on; none with it off. Steady `[BH_WRN] miss interrupt!` (SDIO
  interrupt lost, recovered by the driver's poll) about once per 10 min either way.
- Ruled out: competing network managers (only wpa_supplicant + udhcpc),
  `pocket-usbnet`'s DHCP server (bound to `usb0`), Bluetooth coexistence (no
  paired devices, radio rfkilled), DHCP renewal (24 h lease, renew keeps the
  address), scans while associated (only on an explicit Y), CPU starvation
  (`xradio_bh` is SCHED_FIFO), group-key rekeying (none logged in 4 h).
- History: the beacon-loss drops "a few times an hour" were recorded on
  2026-12-13 in the same change that turned power save on with the screen on
  after 30 s idle (D24); `pocket-net` already notes that default power save
  made the XR829 miss ARP / ssh / companion packets.

**Leading hypothesis, unconfirmed:** firmware beacon loss on the XR829 while
radio power save is on (default `wifi_ps=1`: screen off, and screen on after
30 s idle). Also: with the screen off, `core/net_power.c` does not look at
traffic, so a stream from a network share or a port's download gets power save
at once. **Decision 2026-12-18 (user):** power save no longer engages with the
screen on (D24 reverted in `core/net_power.c`); screen off unchanged. Evidence still needed: journal lines from real drops (`ps=` and the
`[CQM]` kernel line), and an hour-long idle soak with power save on vs off.

Recovery tests (simulated on the device, all passed):

| Test | Simulation | Result |
| :--- | :--- | :--- |
| Plain drop | `iw dev wlan0 disconnect` | `reconnecting` shown; joined in 1 s, address in 3 s |
| Router gone 100 s | network pinned to a bogus BSSID | fast phase 7 requests / 31 s, slow phase saw 6 networks so did nothing drastic; rejoined 3 s after the router was back |
| Dead data path | default route via a silent LAN address | `no_gateway` after 42 s → one reassociate; route back 6 s later |
| No internet | blackhole 1.1.1.1 / 8.8.8.8, dead resolver | `inet=no_internet`, no link action |
| DHCP renew | `udhcpc` SIGUSR1 | same address, connectivity re-checked |
| 300 MB downloads | LAN HTTP | no disconnect, ~1.8 MB/s |

Not verified on hardware: 2-h and 8-h idle runs, screen off/on and suspend
cycles, an emulator running, reboot with the new scripts, a real router power
cycle, and the new UI states on the device (checked in desktop snapshots only).
