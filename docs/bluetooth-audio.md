# Bluetooth Audio Output (A2DP)

**Status:** Live spec, implemented (end-to-end playback to a real sink not yet verified on hardware).
**Code:** `os/board/common/rootfs-overlay/usr/libexec/pocketos/pocket-bt-audio`, `.../pocket-net` (`bt-toggle`, `bt-scan`), `.../pocket-audio-route`, `etc/asound.conf`, `etc/init.d/S15pocket-audio`, `frontend/src/core/audio_out.c`, `frontend/src/main_btaudio.c`, `frontend/src/domains/settings/settings_bt.c`, `frontend/src/shell/shell_chrome.c`.

## 1. Stack

- Controller: XR829 BT over `ttyS1`, attached by `pocket-bt-attach` (`rtk_hciattach -n -s 115200 ttyS1 xradio` + `fw_xr829_bt.bin`). Verified 2026-12-06: `hci0` appears in about 4 s, BlueZ 5.72 reports manufacturer 0x063d, and LE and BR/EDR scanning finds nearby devices.
- `bluetoothd` (BlueZ 5.72) with `BR2_PACKAGE_BLUEZ5_UTILS_PLUGINS_AUDIO=y`, so it has the a2dp/avrcp profiles and `org.bluez.Media1`.
- `bluealsa` (bluez-alsa 4.1.1, `BR2_PACKAGE_BLUEZ_ALSA=y`), started as `bluealsa -S -p a2dp-source --keep-alive=5`. It is an A2DP source only, with SBC only: no HFP/HSP, no microphone, no AAC/aptX. No PipeWire and no PulseAudio.
- Image cost: about 0.8 MB on the rootfs (bluealsa 155 KB, bluealsa-aplay 60 KB, a2dpconf 23 KB, two ALSA plugins 106 KB, libsbc 47 KB, and bluetoothd +410 KB for the audio profiles). RAM: bluealsa uses 2.8 to 5.0 MB RSS when idle. The watcher (`dbus-monitor` + 2 `sh`) uses about 1 MB.

## 2. Lifecycle (radio on = audio stack on)

Nothing runs at boot. Nothing scans in the background.

| Event | Action |
|---|---|
| `pocket-net bt-toggle on` / `bt-scan` | attach, power on, `pocket-bt-audio start`: starts bluealsa and one `dbus-monitor` watcher on bluealsa's ObjectManager, then syncs once (paired devices reconnect on their own). |
| sink connects / disconnects | bluealsa adds/removes `/org/bluealsa/hci0/dev_XX/a2dpsrc/sink` → watcher runs `pocket-bt-audio sync`. |
| `pocket-net bt-toggle off` | `pocket-bt-audio stop`: kills the watcher and bluealsa, routes back to local, then powers the radio off. |

## 3. Routing

ALSA `default` (`/etc/asound.conf`) is a `plug` whose slave comes from `@func refer file "/run/pocketos/asound-route.conf" name "pocket_route.pcm"`. alsa-lib evaluates that function on **every** `snd_pcm_open`, so each new stream follows the route. Long-lived processes (pocket-musicd, the UI) do not need to reload the config. Tested on the host and on the device.

- `pocket_route.pcm "pocket_dmix"`: the speaker or headphones (the codec dmix, as before).
- `pocket_route.pcm "bluealsa"`: the most recently connected A2DP sink (`/etc/alsa/conf.d/20-bluealsa.conf`, device `00:00:00:00:00:00`).
- The file must exist: alsa-lib fails on a missing file. `S15pocket-audio start` creates it before any player starts.
- `/run/pocketos/audio-out` exists only while a sink is connected. It holds 3 lines: `bluetooth`, the device alias, and the bluealsa PCM path. `/run/pocketos/audio-route` (headphones/speaker) still describes the codec. While `audio-out` exists, neither `pocket-audio-route` nor the UI turns the speaker amp (GPIO230) on, and a headphone unplug does not pause music.

### One stream per sink

bluez-alsa (4.x and 5.0) gives each PCM to **one client at a time** (`EBUSY`), and this kernel has no `snd-aloop` to mix in front of it. So, over bluetooth:

- pocket-musicd owns the stream by default. Its miniaudio engine keeps the device open while initialised.
- A video takes the stream: `video_player_play` → `audio_out_take()` sends `RELEASE` to pocket-musicd. `video_player_stop` → `audio_out_give()` sends `ACQUIRE`, which reopens it paused.
- UI sounds are off (`core/sfx.c`). The sink is busy, and A2DP latency (about 150 to 250 ms) makes clicks feel late.
- Games: **open item.** `retroarch.c` should call `audio_out_take()` before `SDL_OpenAudioDevice` and `audio_out_give()` after `SDL_CloseAudioDevice` in `retroarch_stop()`. Until then, a game started while pocket-musicd holds the sink has no game audio. This happens only if music was played since boot. In-game music and game audio cannot play together over bluetooth.
- PortMaster ports already `RELEASE` pocket-musicd, so they get the sink.
- If `bluealsa` cannot be opened, miniaudio falls back to `dmix`. With the amp off, the speaker stays silent; headphones still play.

### Route change, UI side (`main_btaudio.c`, a stat every 500 ms on existing loop ticks)

- **Connect:** an open video takes the stream and gets `ao-reload`. A running game is left alone, and music moves after the game ends. Otherwise music reopens (`RELEASE` + `ACQUIRE`, then `PLAY` if it was playing). Then the volume is reapplied. Toast: `playing on <device>`.
- **Disconnect:** pause video and music, like a headphone unplug. Video gets `ao-reload`, and music reopens on dmix, paused. The amp comes back on for the speaker route. Toast: `bluetooth audio disconnected, paused` (or `bluetooth audio disconnected` if nothing was playing).

## 4. Volume

The master level drives bluealsa's **software volume** for the sink. bluealsa's default for A2DP is SoftVolume = true. AVRCP absolute volume is not used. `core/sys_hw.c` → `pocket-bt-audio volume <0..100>` sets `org.bluealsa.PCM1.Volume` to `round(127 * pct / 100)` on both channels. At 0 % both channels get the mute bit (0x8080). The 101 to 150 % boost stays software gain in the players. On connect, `pocket-bt-audio sync` applies the saved level from `/var/lib/pocketos/boot.conf`. The headphones' own buttons change the sink's volume on top of that.

## 5. UI

- Settings › bluetooth: the header shows `audio: <device>` or `audio: this device`. A connected sink's row reads `connected, playing audio`.
- Top bar: a 24 px headphones icon (`ICON_PHONES`) left of wi-fi while `audio-out` exists.

## 6. Test on a device (pair a speaker or headphones)

1. Settings › connections › bluetooth: turn it on, put the headphones in pairing mode, press X to scan, then A to pair.
2. Expect the toast `playing on <name>`, the headphones icon in the top bar, and `audio: <name>` in the panel. Over SSH: `cat /run/pocketos/audio-out /run/pocketos/asound-route.conf`, `pidof bluealsa`, `tail /var/log/pocketos-bt.log`.
3. Play music: it plays on the headphones. Change the volume, and the headphones follow. Volume 0 mutes.
4. Open a video: its audio plays on the headphones and music is released. Close it, then play music again.
5. Turn the headphones off: playback pauses, with the toast `bluetooth audio disconnected, paused`. Press play: the speaker plays (or the jack, if headphones are plugged in).
6. Turn bluetooth off: `pidof bluealsa dbus-monitor` prints nothing, and the route file says `pocket_dmix`.
7. Optional: `bluealsa-aplay` is not useful here (it is a sink-side player). There is no `aplay` in the image.
