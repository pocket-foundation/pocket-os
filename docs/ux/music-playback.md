# Music playback quality: formats, gapless, crossfade, ReplayGain

Live doc for REQ §7.3 (gapless, crossfade) and the ReplayGain part of §7.3. Lyrics
(§7.7) and music playback speed were removed (user decisions 2026-12-13, D14 / D18).
Code: `daemons/pocket-musicd/player.c` (stream), `ffdec.c` (FFmpeg decoders),
`audio_engine.c` (engine + file backend), `main.c` (queue logic, protocol),
`music_tags*.c` + `tag_cache.c` (tags); UI `frontend/src/domains/media/media_screen.c`,
`media_sheets.c`, `media_music_lists.c`.

## 0. Formats (2026-12-13, D17)

- miniaudio's own decoders: MP3 (`dr_mp3`), FLAC (`dr_flac`), WAV.
- FFmpeg (`ffdec.c`, a miniaudio decoding backend on libavformat + libavcodec, which
  the image already builds for mpv; FFmpeg 4.4 on the device, 5..7 on desktops):
  Opus (`.opus`), AAC and ALAC (`.m4a`), raw ADTS AAC (`.aac`) and Ogg Vorbis
  (`.ogg`, `.oga`; miniaudio has no Vorbis decoder built in, so `.ogg` did not play
  before). Chosen by extension (`ffdec_wants`); one decoder thread, float output at the
  file's own rate, other streams (cover art) discarded; seeks land on the exact frame.
- The scan lists all of them (`has_audio_ext`) and the music browser shows them. Tags:
  Opus and Ogg read their Vorbis comments (title, artist, ReplayGain / R128, duration);
  `.m4a` / `.aac` have no tag reader yet, so they list by file name and their length
  shows once they play.
- Not supported: WMA (no plan), files whose codec this FFmpeg build lacks.

## 1. Gapless playback

- One `ma_sound` reads a custom data source: a ~1 s ring of engine-rate float frames.
  A decode thread (wakes every 200 ms while playing, sleeps on a condition variable
  when paused or idle) fills it from the current track's `ma_decoder`.
- About 10 s (plus the crossfade length) before the current track ends, the daemon
  decides the next track (repeat one: the same file; end of the queue with repeat off:
  none; shuffle: picked then) and opens it ("armed"). When the current decoder runs
  out, the decode thread carries straight on with the armed one in the same ring, so
  the switch lands on the sample boundary. The next track's first frames are decoded
  ~1 s before they are heard.
- Encoder delay / padding: `dr_mp3` (miniaudio 0.11.26) reads the LAME/Xing `Info`
  tag and drops the encoder delay, decoder delay and end padding itself; FLAC stops at
  its STREAMINFO sample count. MP3s without a LAME tag play with their padding.
- One resampler for the whole stream: tracks of the same sample rate keep its phase
  across the switch. A change of sample rate re-creates it at the boundary.
- The daemon follows the player by track id, so `STATUS` moves to the next track the
  moment it is heard (`idx`, `title`, `pos` restart), without a client command.
- Limits: a seek inside the last ring second of a track that has already handed over
  to the next one is ignored. Manual NEXT / PREV / SELECT cut immediately.

Verified on the desktop with the file backend (section 5): a 10 s 440 Hz sine split
into two tracks at a non-frame-aligned sample renders as exactly 10.0000 s with no
discontinuity for FLAC; for LAME MP3 the length is exact and the only residue is the
codec's own edge error, the same as ffmpeg's decode of the two files.

## 2. Crossfade

- Options sheet row **crossfade**: `off` (default) → `2 s` → `4 s` → `6 s`.
- Equal-power ramp (cos / sin, exact every 64 frames) over the last N seconds of the
  outgoing track; the incoming track is "now playing" from the start of the fade.
- Automatic exceptions (gapless instead):
  - **Album continuity:** the next track has the same album and album artist and the
    next track number (or disc + 1, track 1). Live albums and mixes keep running even
    with shuffle off and crossfade on. Untagged tracks (no track number) do crossfade.
  - Repeat one; manual skips; tracks whose sample rates differ (the mix happens before
    resampling); the fade is clamped to half of the shorter track.

## 3. ReplayGain

- Tags: `REPLAYGAIN_TRACK_GAIN`, `REPLAYGAIN_ALBUM_GAIN`, `REPLAYGAIN_TRACK_PEAK`,
  `REPLAYGAIN_ALBUM_PEAK` as Vorbis comments (FLAC, Ogg, Opus) and ID3v2 `TXXX`
  frames; Opus `R128_TRACK_GAIN` / `R128_ALBUM_GAIN` (Q7.8 dB at -23 LUFS, +5 dB to
  the ReplayGain reference). Stored in the tag cache (`music_tags.cache` format 2: a
  v1 cache is rescanned once).
- Options sheet row **replaygain**: `off` / `track` (default) / `album`. Track mode
  falls back to the album gain and album mode to the track gain; untagged files are
  left alone. `rg_preamp` (dB, default 0) lives in `music.conf` only.
- Clipping: the gain is lowered so that peak × gain ≤ 1.0 when a peak is tagged.
- One gain stage: the ring read multiplies each sample once by master volume ×
  ReplayGain of the segment being heard (switched exactly at the track boundary;
  during a crossfade the outgoing track carries the ratio of the two gains). A gain of
  1.0 is a plain copy, so off costs nothing extra. The EQ's anti-clip pre-gain is
  folded into its first biquad (`eq.c`), so there is no separate pass.
- Changing the mode re-gains the playing and the armed track at once.

## 4. Protocol (pocket-musicd, one line in, reply, close)

| Request | Reply |
|---|---|
| `PLAYBACK` | `PLAYBACK <crossfade s> <replaygain 0 off\|1 track\|2 album> <preamp dB>` |
| `XFADE <0..12>` | same line (saved to `music.conf` 2 s later) |
| `RGAIN <0\|1\|2>` | same line (saved) |
| `TIME` | `TIME <pos ms> <dur ms> <playing> <idx>` |
| `OUTPUT <browser id> <name>`, `OUTPUT handheld` | `OK`, `ERR video`, `ERR released`: where the sound comes out (`docs/web-companion.md` "One player") |
| `REPORT <id> <seq> <pos ms> <len ms> <state>` | `STATUS` line, or `ERR gone`: what the playing browser does |
| `OUTDROP <id>` | `OK`: this browser is gone; paused, back here |
| `OVOL <0..100>`, `SEEKMS <ms>` | `OK`: the browser's volume; jump to a place |
| `OUTFILES` | `seq`, `cur <path>`, `next <path>`: what the browser streams |
| `HUSH` | `OK`: pause if the sound comes out of this device; a browser plays on. For headphones or bluetooth going away and for a game that starts. An older daemon answers with its status; callers then send `PAUSE` (`music_client.c`, `pocket-audio-route`) |
| `WEB <request>`, `WEBAUTO <request>` | this `QUEUE` or `PLAYDIR` comes from a browser: the list then stays as it is; `WEBAUTO`: random songs of the library may follow at its end |
| `AUTOPLAY <0\|1>` | `OK`: random songs behind a browser's list (20 when 5 or fewer are left); kept in `music.conf` |
| `JUMP <uid> <index> <qrev>` | plays that row of the list, wherever it is by now |
| `PLAYDIR <dir>\t<file>[\t<sort>[\t<hidden>[\t<mixed 0\|1\|2>]]]` | `mixed` 1: songs and videos, 2: videos only |

`QMOVE` and `QRM` may end with the `qrev` the caller saw (`ERR stale` when the list changed since); `QADD -2` appends. A list from a browser holds at most 500 rows.

`STATUS` also has `shuf rep cust posms next out oseq oerr olost ovol oup rel vid qrev lrev auto aplay lid oid oname` (before `title`). `LIST` lines end with `uid`, `auto` (a random song) and `gone` (a browser's list only: the file is not there any more); ReplayGain is not listed.
`music.conf` gains `crossfade=`, `replaygain=`, `rg_preamp=` next to the EQ keys.

## 5. Testing on the desktop

`POCKET_MUSIC_DUMP=<file>` makes the daemon render the final mix (after the EQ) as raw
float32 stereo 48 kHz into `<file>` instead of opening a device, paced at
`POCKET_MUSIC_DUMP_SPEED` × real time. Check a gapless pair by looking for silence or a
step in the sine prediction residual `x[n] - 2cos(w)x[n-1] + x[n-2]` around the boundary.

## 6. CPU

Desktop x86, 30 s of playback, whole daemon: FLAC 50 ms (old resource-manager stream
path: 70 ms), MP3 256k 70 ms (old: 90 ms). The ring adds one copy per sample; crossfade
adds a second decoder for N seconds; ReplayGain adds nothing when the gain is 1.0.
Not yet measured on the Brick (A53).
