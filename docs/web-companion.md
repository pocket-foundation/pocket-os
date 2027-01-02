# LAN Web Companion (`pocket-webd`)

PocketOS's browser companion (requirements §15). It is PocketOS's first Rust component: `daemons/pocket-webd/` (Cargo project, AGPL-3.0-only), packaged as `os/package/pocket-webd/` and started by `S30pocket-webd`.

- **Off by default.** The daemon runs from boot but opens no TCP port until the handheld enables it over a local control socket. The enabled flag is kept in `/mnt/SD1/.pocketos/webd.state`, so the companion comes back after a reboot only if the user left it on (§15.3).
- **LAN only.** It binds to one private IPv4 address (RFC 1918 or 169.254/16; `wlan0` preferred), never `0.0.0.0`, on port 8080.
- **No separate library.** File views read the filesystem. Music goes through `pocket-musicd`'s socket, the same service the handheld uses (§15.1).
- **Small.** One tokio I/O thread plus at most 4 blocking threads for filesystem work. About 3.5 MB RSS when idle on the device (2026-12-12); version 2 (2026-12-26), measured in the build container: 3.3 MB idle, 3.9 MB with a page open, 4.6 MB while a film is repacked (ffmpeg itself 26 MB, only then), against 2.9 and 3.3 MB before. 2.0 MB stripped aarch64 binary. The web app (HTML, CSS, JS, the Inter font, one logo; 332 KB, sent uncompressed, then kept by the browser with an `ETag`) is built into the binary.
- **No indexing.** Lists are built per request from the filesystem or pocket-musicd. Pictures come only from what the handheld already cached (album art, video frames, book covers) or poster files next to the media, re-wrapped as BMP: webd never decodes or scales an image.

## Control socket protocol (for the C UI)

Path: `/tmp/pocket-webd.sock` (env `POCKET_WEBD_SOCK`), `AF_UNIX` / `SOCK_STREAM`, mode `0600`.

- The client writes one request line terminated by `\n`. The daemon writes back exactly one line terminated by `\n`.
- You can send several requests on one connection. The daemon closes a connection after 5 s with no request, or on EOF.
- A request line can be up to 256 bytes. Commands are not case-sensitive. Arguments are separated by one space.
- A second daemon does not take over a live socket. It exits with an error.

| Request | Response | Effect |
| :--- | :--- | :--- |
| `PING` | `PONG` | Liveness check. |
| `STATUS` | one JSON object (below) | No side effects. While on, it may mint a fresh QR token when the old one expired or was used. |
| `ENABLE` | `OK` | Saves `enabled=1`, picks a **new PIN**, and starts listening once a LAN address exists. |
| `DISABLE` | `OK` | Saves `enabled=0`, **revokes all sessions**, cancels uploads (their partial files are deleted) and stops listening (3 s drain, then abort). |
| `NEWPIN` | `OK` | New PIN. The outstanding QR token is invalidated. Existing sessions stay. |
| `REVOKE_ALL` | `OK` | All browser sessions lose access immediately. |
| `REVOKE <id>` | `OK` or `ERR not_found` | Revokes one session (`id` from `STATUS.sessions[].id`). |
| `RETRY` | `OK` | Re-runs bind/IP detection now, e.g. after `port_busy` or when Wi-Fi comes up. The daemon also does this every 3 s on its own while enabled (disabled, its supervisor sleeps until `ENABLE`). |
| `DEVICE awake\|screen_off [ps=0\|1]` | `OK` or `ERR bad_state` | Screen state from the UI (`core/net_power.c`, on edges only); `ps=1` = Wi-Fi power save engaged. Shown to browsers ("device power" below). |
| `SLEEPING [reason]` | `OK` | Sent synchronously (1.2 s timeout) right before suspend. Marks the device `sleeping`, remembers how many uploads were open, wakes every `/api/power/wait` long poll and waits 300 ms (only if one was waiting) before replying, so the note is on the wire before Wi-Fi goes down. `reason`: `user` (power button / control center, default), `auto` (auto sleep), `timer` (sleep timer). |
| anything else | `ERR unknown_command` / `ERR empty` / `ERR too_long` | |

`ENABLE`/`DISABLE`/`RETRY` reply after the listener has been reconciled. A `STATUS` sent right after them shows the new `state`.

### `STATUS` JSON

The whole object is on a single line. Key order is not guaranteed.

```json
{"v":1,"enabled":true,"state":"on","error":"","iface":"wlan0","ip":"192.168.1.23","port":8080,
 "url":"http://192.168.1.23:8080/","pin":"482913",
 "qr_url":"http://192.168.1.23:8080/#pair=9f0c…(32 hex)","qr_expires_in":57,
 "qr_size":33,"qr":["111111101…","100000101…", "… 33 rows of 33 chars …"],
 "paired_sessions":1,
 "sessions":[{"id":"a1b2c3d4","label":"safari on iphone","ip":"192.168.1.40","created":1764950000,"last_seen":1764950100}],
 "pair_seq":3,"uploads_active":1,
 "uploads":[{"id":7,"name":"Chrono Trigger (USA).sfc","root":"roms","bytes":1048576,"total":3145728}]}
```

| Field | Meaning / UI use |
| :--- | :--- |
| `enabled` | User intent (the toggle). It can be `true` while `state` is not `on`. |
| `state` | `off`, `on`, `no_network` (enabled but no private IPv4 address), `port_busy` (another process owns the port: show "port in use" and a Retry that sends `RETRY`), `error` (see `error`). |
| `url`, `ip`, `port`, `iface` | Address to show. Empty unless `state=="on"`. |
| `pin` | 6-digit manual PIN. **Only present over this socket while `on`.** The HTTP API never returns it. |
| `qr_url` | URL + one-time pairing token in the fragment (`#pair=`). Fragments are never sent to the server or written to logs. |
| `qr_size`, `qr` | QR module matrix of `qr_url`: `qr_size` strings, each `qr_size` chars, `'1'` = dark module. No quiet zone included. ECC level L. Size is 29 to 37 for normal LAN URLs. |
| `qr_expires_in` | Seconds left on the token (default 60, env `POCKET_WEBD_QR_TTL`, clamped 30–300). |
| `paired_sessions`, `sessions` | Connected browsers (§15.6). `created`/`last_seen` are Unix seconds. |
| `pair_seq` | Goes up by 1 on every successful pairing. When it increases, show a "new browser connected" toast (§15.4 step 8). |
| `uploads_active`, `uploads` | Transfers in progress, for a Files/Control Center indicator. |
| `busy` | A companion operation is in progress: a request or response stream is open (`active_requests > 0`, e.g. a download), an upload runs, or a non-polling API call happened in the last 30 s. The UI keeps Wi-Fi power save off. |
| `active_requests` | Open requests / response bodies, polls excluded. |
| `last_request_age_ms` | Milliseconds since the last operation ended (`-1` = none yet). |
| `device`, `power_save` | What the UI last reported (`awake`, `screen_off`, `sleeping`). |

### Drawing the QR in SDL2

Poll `STATUS` about once per second while the QR is on screen. Redraw only when `qr_url` changes. The token rotates after it is used or after `qr_expires_in`, so a stale QR stops working.

```c
/* qr rows parsed from STATUS; draw a light square with a 4-module quiet zone */
int n = qr_size, quiet = 4, mod = 6;                  /* 33+8 modules * 6 px = 246 px */
SDL_Rect bg = {x, y, (n + 2 * quiet) * mod, (n + 2 * quiet) * mod};
SDL_SetRenderDrawColor(r, 0xFF, 0xFF, 0xFF, 0xFF);    /* QR needs dark-on-light in every theme */
SDL_RenderFillRect(r, &bg);
SDL_SetRenderDrawColor(r, 0x1C, 0x20, 0x1F, 0xFF);
for (int row = 0; row < n; ++row)
    for (int col = 0; col < n; ++col)
        if (qr[row][col] == '1') {
            SDL_Rect m = {x + (quiet + col) * mod, y + (quiet + row) * mod, mod, mod};
            SDL_RenderFillRect(r, &m);
        }
```

Pick `mod` so the QR is at least about 200 px on the 324 PPI panel; 6 px works for sizes up to 37. Show `url` and `pin` next to the QR in large type (title/heading sizes per `docs/ux/00-foundations-and-shell.md`).

### Minimal C client

This has the same shape as `daemons/pocket-musicd/music_client.c`.

```c
int webd_cmd(const char *cmd, char *resp, size_t cap) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    const char *p = getenv("POCKET_WEBD_SOCK");
    snprintf(a.sun_path, sizeof a.sun_path, "%s", (p && *p) ? p : "/tmp/pocket-webd.sock");
    struct timeval tv = {.tv_sec = 1};                       /* never block the UI thread long */
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    if (connect(fd, (struct sockaddr *)&a, sizeof a) < 0) { close(fd); return -1; }
    char line[300]; int n = snprintf(line, sizeof line, "%s\n", cmd);
    if (write(fd, line, (size_t)n) != n) { close(fd); return -1; }
    size_t off = 0;                                          /* read until '\n' (STATUS is ~2-4 KB) */
    while (off + 1 < cap) {
        ssize_t r = read(fd, resp + off, cap - 1 - off);
        if (r <= 0) break;
        off += (size_t)r;
        if (resp[off - 1] == '\n') break;
    }
    resp[off] = '\0';
    close(fd);
    return off ? 0 : -1;
}
```

Use a 16 KB buffer for `STATUS`. Parse it with a small JSON reader, or pull out the needed keys (`"state":"`, `"url":"`, `"pin":"`, `"qr_size":`, `"qr":[`). The values never contain escaped quotes, except session labels and upload names, which come from user input.

### Device UI integration (C side)

- **Client:** `frontend/src/core/webd_client.{c,h}`. One SDL worker thread does all socket I/O with 1 s timeouts and caches the parsed `STATUS` behind a mutex. It polls every 1 s while a companion UI is on screen (`webd_interest()`), every 3 s while the companion is enabled (so pairing toasts work anywhere), and not at all otherwise (one probe at startup); between polls it sleeps on a condition variable (no wakeups while the companion is off and no companion UI is open). Commands (`webd_command()`) are queued, wake it and are followed by an immediate `STATUS`. Auto-sleep is held off only by sessions whose `last_seen` is within 10 min (`webd_recent_sessions`), not by every stored pairing.
- **Files -> Network tab** (`domains/files/files_net.c`): toggle, URL and PIN in large tabular digits, the QR (one filled rect per dark module, cached in a texture, rebuilt when `qr_url` changes), "new pin", "sign out all", per-session revoke, upload progress. `no_network`, `port_busy` (Retry sends `RETRY`), `error`, disabled and "service not running" states have their own copy.
- The Control Center has no companion tile since 2026-12-26: the switch is in Files › companion.
- **Toast** "new browser connected" when `pair_seq` increases (`shell.c`, per frame, no extra polling).
- **Device power** (`core/net_power.c`): `DEVICE …` on screen / power-save edges, `SLEEPING <reason>` from `shell_do_sleep` before every suspend (power dialog › sleep). Wi-Fi power save rule: `docs/ux/network-settings.md` §9.1.
- **Snapshots:** `POCKETOS_SNAPSHOT` never sends commands. `POCKETOS_FAKE_WEBD_STATUS=<json file>` feeds a canned `STATUS` instead of the socket.
- **Incognito mode (§15.3):** not wired yet. Send `DISABLE` on entry; on exit send `ENABLE` only if it was enabled before. A `SUSPEND` command that keeps the saved flag does not exist yet.
- **Settings:** port selection is not exposed (env `POCKET_WEBD_PORT` only).

## Security model (§15.4–15.6)

| Threat | Measure |
| :--- | :--- |
| Guessing the PIN | 6-digit PIN from `/dev/urandom` (rejection sampling), new on every `ENABLE`, rotatable via `NEWPIN`. Compared in constant time. Per-IP progressive lockout: after every 5 failures the lockout is 30 s, then 60 s, 120 s, … up to 15 min, and the strike count resets after 1 h quiet or on success. A global breaker locks pairing for everyone for 60 s after 30 failures in 5 min (distributed guessing). Failures are logged with the IP, never the attempted secret. |
| QR token | 128-bit random, one-time, 60 s default lifetime, scoped to pairing, never the PIN. Rotation and expiry invalidate it. The web app removes it from the URL bar and history (`history.replaceState`) before doing anything else. |
| Session theft / reuse | 256-bit random cookie token `pwd_sid`, `HttpOnly; SameSite=Strict; Path=/`. 14 days idle and 30 days absolute expiry (env `POCKET_WEBD_SESSION_IDLE_MIN`, `POCKET_WEBD_SESSION_MAX_H`; 2026-12-07, was 30 min / 24 h, which made browsers re-pair constantly). At most 8 sessions; the least recently used is evicted. Sessions are saved to `/mnt/SD1/.pocketos/webd.sessions` (one line per session: token, id, csrf, times, ip, label; written within 3 s of a change, last-seen at most every 5 min, and on exit), so a daemon restart or reboot keeps paired browsers. The tokens are stored in the clear there: the file is never reachable over the web (hidden names are refused), and whoever holds the card has its data anyway. `DISABLE` or `REVOKE*` still ends them immediately. The PIN never becomes the session credential. |
| CSRF | Every non-GET API call needs `X-CSRF-Token` equal to the session's 128-bit CSRF token (constant-time compare). Non-GET requests must also carry an `Origin` that equals `http://<Host>`. `Sec-Fetch-Site: cross-site` is refused. JSON endpoints require `Content-Type: application/json`, which a cross-site form cannot send. There are no CORS headers at all, so the API is same-origin only. |
| DNS rebinding | The `Host` header must equal `<bound-ip>:<port>` (plus `localhost:<port>` only when bound to loopback, plus `POCKET_WEBD_EXTRA_HOSTS`). Anything else gets `421 bad_host`. |
| Path traversal / arbitrary FS access | Every path is `(root id, relative path)`. Paths that come from elsewhere (musicd `PATH`, the recents file, folder cover images) are mapped back through `Roots::locate` (canonicalised, must sit under a root, no hidden component) before anything is served, so a stray absolute path from another process cannot reach outside the roots. `..`, `.`, NUL and backslash are rejected outright, not normalised. Existing targets are `canonicalize`d and must stay under the canonical root, so symlinks out of a root are refused. Delete/rename resolve only the parent, so deleting a symlink removes the link and never its target. New names must be one exFAT-safe component. Roots: `card` = all of `/mnt/SD1` (the explorer's default view, 2026-12-07), plus `/mnt/SD1/{roms,musics,videos,books,photos,bios,saves}` as API ids, plus `sd2` = `$POCKET_SD2_ROOT`, else `/mnt/SD2` only while it is a mount point in `/proc/mounts` (an empty `/mnt/SD2` directory on the rootfs is never written to). Hidden names (a leading `.`, e.g. `.pocketos` with settings, Wi-Fi keys and sessions) are refused in any path, never listed and cannot be created. Nothing else is reachable, a root itself cannot be deleted, and there is no shell or admin endpoint. |
| Upload abuse / corruption | Requires `Content-Length`. Limit 8 GiB (`POCKET_WEBD_MAX_UPLOAD_MB`). A free-space check against `statvfs` keeps a 64 MiB reserve (`POCKET_WEBD_FREE_RESERVE_MB`); a card that does not tell its size is not refused, a full one ends the write. At most 3 uploads at once (`POCKET_WEBD_MAX_UPLOADS`). The body is streamed (256 KiB buffer, never held in memory) to `.<name>.<rand>.pocket-part` with `O_CREAT|O_EXCL|O_NOFOLLOW`. It is then size-verified, `fsync`ed and `rename`d. Disconnect, stall (60 s), cancel or any error deletes the part file through a Drop guard, so a completed file is never truncated. Part files are hidden from listings. Existing files are not overwritten without `overwrite=1`, and directories and symlinks are never overwritten. |
| Script execution / sniffing | Downloads are `application/octet-stream` + `attachment` with a sanitised RFC 6266 filename. `inline=1` is honoured only for PNG/JPEG/GIF/WebP/BMP (never SVG/HTML). Each download carries `CSP: default-src 'none'; sandbox`. `/api/stream` serves inline only an extension allowlist (audio, video, raster images, EPUB/CBZ as zip, TXT as `text/plain`, PDF), every one with `CSP … sandbox` except PDF, which gets `default-src 'none'; object-src 'self'` so the browser's own viewer can render it (never framed: `X-Frame-Options: DENY`). The in-browser EPUB reader rebuilds book markup element by element from an allowlist (no script, style, form, event or style attribute survives; images become `blob:` URLs), so book content never runs in the app's origin. All responses send `X-Content-Type-Options: nosniff`, `X-Frame-Options: DENY`, `Referrer-Policy: no-referrer`, COOP/CORP `same-origin` and a restrictive `Permissions-Policy`. The app CSP is `default-src 'none'; script-src 'self'; style-src 'self'; …; frame-ancestors 'none'`, so there is no inline script or style. |
| Floods | Per IP and second (429 + `Retry-After`), in three budgets so that a wall of covers cannot get a pause refused: 200 for the page's own files, 40 for the player's commands, reports, film data and events, 40 for everything else. The page paces its pictures (20/s) and waits and asks again after a 429, also for a film's stream. JSON bodies are capped at 64 KiB. Directory listings are capped at 10 000 entries, video / book lists at 2 000. |
| musicd line injection | Requests to pocket-musicd are single lines of at most 590 bytes. Playlist names must be 1–64 characters with no control character or `|`; folder and file paths sent in `PLAYDIR` / `p:` are sandbox-resolved and refused if they contain a tab or newline; indices are range-checked. |
| Stale listener | Each listener has a generation number. Requests that arrive on a connection from an older listener get 503. |

**Plain HTTP:** §15.5 permits HTTP on a trusted offline LAN if the risk is documented. The traffic, including the session cookie, is not encrypted. Someone on the same Wi-Fi who can sniff traffic could take over a session until it expires or is revoked. Because the connection is not HTTPS, the cookie cannot carry the `Secure` flag. To limit the exposure: the companion is off by default, LAN-only, and the PIN rotates on every enable and is never put in a URL or a log. The pair page tells the user it is "local network only · plain http". HTTPS with a device-pairing trust flow is future work.

## HTTP API

All JSON. Errors are `{"error":"<code>"[,"retry_after":s]}`. Every `/api/*` route except `session`, `pair/pin` and `pair/qr` needs the session cookie. Non-GET requests also need `X-CSRF-Token` and `Origin`.

| Method & path | Body / query | Notes |
| :--- | :--- | :--- |
| `GET /api/session` | | `{authenticated:false}` or `{authenticated, session_id, csrf, label, idle_timeout, expires_in}` |
| `POST /api/pair/pin` | `{pin}` | Sets the cookie and returns `{csrf, session_id}`. Errors: `401 bad_pin`, `429 locked_out` |
| `POST /api/pair/qr` | `{token}` | Same as above. The token is single use |
| `POST /api/logout` | | Revokes this session |
| `GET /api/sessions` / `DELETE /api/sessions/:id` | | List (with `current`) / revoke one |
| `GET /api/device` | | hostname, version (`/etc/pocketos/version`), uptime, battery (`/sys/class/power_supply/*`), SD storage, memory, temperature, network, sessions, uploads, music status, `power` (below) |
| `GET /api/power/wait` | `?seq=` | Long poll: answers at once when the power state's `seq` differs, else when it changes or after 20 s. Body: `{device, power_save, reason, since, uploads_at_sleep, seq}` |
| `GET /api/roots` | | `[{id, available, free, total, room, read_only}]`: `room` = what uploads may take (free without the 64 MiB reserve); `total` 0 = not known |
| `GET /api/files` | `?root=&path=` | `{root, path, entries:[{name,dir,size,mtime,link}], truncated, skipped, writable, read_only, space}`: `space` = `{free, total, room}` of the card (one `statvfs`), `null` when it does not say; `read_only` = the mount |
| `POST /api/mkdir` | `{root, path, name}` | `409 exists`, `400 bad_name` |
| `POST /api/rename` | `{root, path, name}` | Within the same folder. `409 exists` |
| `POST /api/move`, `POST /api/copy` | `{root, paths, dest_root, dest_dir}` | Nothing is overwritten (`409 exists`). Another card or a copy runs in the background, one at a time; a move deletes the original only after the copy is on the card (`syncfs`): `{job}`, then followed in `news` and `GET /api/uploads` |
| `POST /api/delete` | `{root, paths}` | `{deleted, error}`: one that fails does not stop the others, one that is gone already counts. Folders are removed recursively (the UI asks first). The root cannot be deleted |
| `GET /api/download` | `?root=&path=[&inline=1]` | Streams the file (64 KiB chunks) as an attachment |
| `PUT /api/upload` | `?root=&path=&name=[&overwrite=1]`, raw body | `201`. Errors: `409 exists`, `411`, `413 too_large`, `429 too_many_uploads`, `507 no_space`, `403 read_only`, `409 cancelled`. `GET /api/upload/check` (same query and `size`) says the same before a body is sent. Both have their own budget of 200 requests a second |
| `GET /api/uploads` / `DELETE /api/uploads/:id` | | Active + last 30 finished / cancel |
| `GET /api/music/status`, `GET /api/music/tracks` | | Parsed musicd `STATUS` / `LIST`: `{qrev, tracks}`; each row has its own number `uid` while it is in the list, `auto` (a random song) and `gone` (not on the card) |
| `POST /api/music/cmd` | `{cmd, value?}` | Whitelist: `toggle play pause stop next prev`, `seek ±3600`, `vol 0–150`, `select n`, `shuffle 0/1`, `repeat 0–2`. The latest command wins (§15.6) |
| `POST /api/music/playfile` | `{root, path}` | Sandboxed audio file → musicd `PLAYFILE` |
| `GET /api/music/library` | | `{gen, tracks}` from musicd `LIBLIST` (the whole library; tracks carry `idx, title, artist, album, albumartist, track, disc, year, dur, liked, video`). Songs / albums / artists are grouped in the page like the handheld's tabs |
| `GET /api/music/playlists` | | `{gen, playlists:[{name, items, missing}]}` from `PLAYLISTS` (`items`: library indices, `-1` missing, `-2` video) |
| `POST /api/music/playlist` | `{op, name, new_name?, songs?, current?, file?, pos?, to?}` | `op`: `new add rm move rename delete` → `PLNEW PLADD PLRM PLMOVE PLREN PLDEL`. Source: `songs` (library indices), `current`, or `file` `{root,path}` (a file or the songs directly in a folder). Never touches song files. Errors `bad_name`, `exists`, `not_found`, `playlist_full`, `nothing_to_add` |
| `POST /api/music/play` | `{lib}` \| `{queue, start}` \| `{file:{root,path}, sort?, videos?}`, with `to?, vol?, at?, source?` | What plays from now on. `lib` or `queue`: songs of the library, random songs follow when Autoplay is on. `file`: its folder, songs and videos in the order of `sort` (`name`, `size`, `newest`: the page sends the order it shows, so the list is what the person sees) and by the handheld's hidden-files setting; `videos`: only the videos. `to` = the browser that shall sound, `vol` its volume, `at` = start there (whole ms), `source` `{kind, name, page}` = what "Playing from" says. The same song of the same folder again: `same: true`, nothing restarts. At most 500 rows. `409 audio_in_use` while a game holds the audio |
| `POST /api/music/queue` | `{op, …}` | `jump {uid, from, rev}`, `next` / `add {songs}`, `move {from, to, rev}`, `rm {from, rev}`, `clear`. `rev` = the `qrev` the page saw; `409 stale_queue` when the list changed since |
| `GET /api/music/where` | `?idx=` | `{root, path}` of a library song |
| `POST /api/music/like` | `{idx, on}` | `LIKE idx 0/1` (`-1` = current song) |
| `GET /api/events` | | Server-sent events, the page's only standing connection: `music` (the player, see "One player"; sent only when something changed that a page cannot work out itself), `device` (as `GET /api/device`, every 2 s; every 20 s with the screen off and no browser in use), `power`, `news` (what else changed: files, marks, open browsers, running copies, the game that runs), `ping` (12 s) |
| `POST /api/music/output` | `{id, to, vol?}` | `to`: `browser` (the sound goes on in the browser with this id), `handheld`, `gone` (the page is being closed). Answer `{ok, music}`; `409 audio_in_use` while a game has the handheld's sound |
| `POST /api/music/report` | `{id, seq, pos, len, state}` | What the playing browser does: seconds, `state` `playing waiting paused ended blocked failed`. Every 4 s while playing, 30 s paused, and at every change. Answer `{music}`, with `gone:true` when this browser is not the output |
| `GET /api/music/file/:token` | `Range` | The song a playing browser was told to play (`file`, `next_file` in the state). Unguessable names, valid for the last 12 songs handed out; never a path or a row number |
| `GET /api/music/art` | `?albumartist&album&artist&title[&small=1][&idx&gen]`, or `?row=` (a row of what plays) | The handheld's cover cache `<card>/.pocketos/music-art/<key>-424.art`, else `-208` (`small`: `-48`; the sizes of `media_artwork.h`, key = FNV over the lowercased album artist + album, as `media_artwork.c`) as BMP; else the picture inside the song (`songpic.rs`, for albums the handheld has not shown yet); else `cover/folder/front.jpg/png` next to the song (`idx`); else `404 no_art` (the page draws a placeholder) |
| `GET /api/videos` | | Every video under `videos/`, two folder levels deep, sorted by title (the handheld's own scan, `media_library.c`): `{title, path, folder, ext, size, mtime, prog, watched, at, place}`; `prog` (permille) from recent activity; `at` = the exact second the handheld left it (null = none), `place` = a word that changes whenever the handheld's place does |
| `POST /api/place` | `{root, path, kind, a, b}` | Where this browser left a film or a book ("Places") |
| `GET /api/film`, `GET /api/film/sub`, `GET /api/film/data` | | A film's tracks, a subtitle file beside it, the film repacked ("Films") |
| `GET /api/videos/thumb` | `?root=&path=` | Poster next to the video (`<stem>.jpg/png`, `-poster`, `-thumb`, `poster/folder/cover`), else the frame the handheld saved where you stopped (`video-thumbs/<fnv(path)>.vth`) as BMP, else 404 |
| `GET /api/books` | | Books under `books/` (3 levels; epub pdf cbz cbr txt) with `prog` / `chapter` from the handheld reader's position file; `place` as for videos |
| `GET /api/books/cover` | `?root=&path=` | The cover the handheld's shelf cached (`reader/<key>.cv2`, whole, up to 204×306; else the older `.cov`, 160×240) as BMP, else 404 |
| `GET /api/games/summary` | `?days=7` (1–800) | `{library, clock, today_is, first_day, span, today, week, total, games, finished, days:[{day, secs}], systems:[{id, tag, name, games}]}`. See "Games" |
| `GET /api/games` | `?sort=&system=&q=&favorite=1&offset=&limit=` | `sort`: `played` (default), `last`, `finished`, `title` (the whole library). `{total, offset, games:[game]}`, 100 at a time, at most 500 |
| `GET /api/games/:id` | `?days=7` | One `game` plus `week` and `days` |
| `GET /api/games/:id/cover` | | The picture the handheld would show, only from inside the shared folders, at most 8 MB; else 404 |
| `POST /api/games/:id` | `{favorite?, finished?, forget?}` | Sets or removes the marks; `forget` only for a game that is gone. A browser can never start a game. Answer `{ok, game}`; `507 not_saved` when the card refuses |
| `GET /api/recents` | | The UI's recent activity (`$POCKETOS_RECENTS`, else `<card>/.pocketos/recents.tsv`): `{cat, ts, title, sub, prog, root?, path?}`; `root`/`path` only when the file is inside a root |
| `GET /api/stream` | `?root=&path=`, `Range` | Range-capable inline streaming for `<audio>`, `<video>`, the photo viewer and the readers (single range, `206`/`416`) |

## One player

`pocket-musicd` is the only owner of the queue, the song, the place, play / pause, shuffle and repeat. The handheld and every page show the same player and send it commands. Where the sound comes out ("output") is a property of that player: the handheld, or one browser.

- **To a browser:** `POST output` → musicd `OUTPUT <id> <name>`: silence here, and the browser goes on at the same place. `oseq` in the state goes up whenever the browser has to load or jump; it answers with reports carrying that number, and a report for an older number moves nothing.
- **Back:** `to: handheld`, or `R3` on the handheld. It goes on at the same place.
- **The browser goes quiet:** after 12 s while playing (90 s paused), at once when its page is closed or its access revoked, musicd takes the player back, **paused** at the last place it heard of. The handheld never starts aloud by itself. When that browser answers again and nobody used the player since, it is the output again; a page that sees it was given up (`out_lost`) asks for that before it falls silent.
- **A tap is missing** (browsers refuse sound without one): `out_err: "blocked"`. **Can't play the file:** `"failed"`. Both are shown on both sides.
- **A game** takes the handheld's sound, not the browser's.
- **Videos** are items of the list like songs and play where the sound comes out: in a browser in its video player. One that cannot be played is skipped after 10 s.
- **The list does not change by itself.** A click, next, shuffle or another output only move the mark. It changes when something else is opened, by hand, or at its end: with 5 or fewer songs left, 20 random songs of the library are appended (never a song twice), only for music opened from the library, not for a folder from Files, videos or repeat. Autoplay switches that off; it is one setting, kept on the handheld.
- **Nothing is playing yet:** music starts in the browser in use, or on PocketOS (Settings, per browser).
- **State numbers:** every state has `boot` and `rev`; a page drops one with a lower `rev`. `boot` changes when webd restarts.
- webd asks musicd every 300 ms only while a page is connected, every 2 s with the screen off and no browser in use ("in use": something open, playing or uploading, or asked for in the last 30 s; `quiet()` in `power.rs`). Commands are always seen at once. With nobody connected nothing runs.

The `music` state: `available playing idx count pos posms dur vol gen kind stopped shuffle repeat custom next title artist`, `out out_id out_name out_vol out_err out_lost out_up oseq released`, `qrev lrev lid auto autoplay folder_queue source card video`, `file next_file` (tokens, only while a browser plays), `rev boot`.

## Games

Read by `src/games.rs` from the handheld's own files in `<card>/.pocketos`. Nothing is scanned or counted here. If the Games screen was never opened since this version, there is no `games.tsv` yet: `library` is false and only games with play time are listed, named after their files.

| File | Written by | Holds |
| :--- | :--- | :--- |
| `games.tsv` | handheld | The library (after a scan, only when it changed) |
| `playtime.tsv` | handheld | Seconds, plays, first and last played per game |
| `playdays.tsv` | handheld | Seconds per game and local day, the first counted day, the time zone. At most 20 000 entries; past that the oldest days go |
| `favorites.tsv`, `finished.tsv` | **both** | One line per game. Every change on either side: take `marks.lock` (`flock`), read the file again, change one line, rename the new file into place. Nobody writes back an older copy |

A `game`: `{id, title, system, system_name, genre, year, maker, players, gone, favorite, secs, plays, first, last, first_day, last_day, finished}`; `finished` is null or `{when, day, secs}` (`secs` = play time at that moment); times are Unix seconds, 0 = the clock was not set; `gone` = not on the card any more. `week` = the last 7 local days, today included; `span` = how many of these were counted; `total` can be more than the sum of the days, because time from before the days were counted, and time with the clock not set, is only in the total. The handheld answers the same from `games_stats.c`; `testdata/games` is a card both sides must read alike.

## Places (videos and books)

Both ways. **Handheld to browser:** the exact second of a video, the chapter of an EPUB, the page of a comic. **Browser to handheld:** `POST /api/place` (a film every 10 s, on pause and at the end) writes `<card>/.pocketos/places.tsv`: `V|B`, file, place, length, Unix time; at most 300 lines. Only webd writes it. The handheld reads it when it opens that film or book and goes on from there if it is newer than what it knows (`core/companion.c`), and deletes it with its history. Nothing is written while incognito is on.

The other small files between the two: `/tmp/pocket-ui.state` (written by the UI, in RAM: incognito, the running game, its process id) and `forget.tsv` (games a browser forgot; the handheld takes them out of its play time).

## Films

A film the browser can play as it is, with its usual sound track, is streamed as it is (`/api/stream`). Another sound track, subtitles from inside the file, or a container the browser does not know: `src/film.rs` has ffmpeg repack it while it plays. **The picture is always copied**, the sound too when that browser can play it, else FLAC, else AAC with the fast coder. The file is only read, nothing is written to the card.

- **One answer, no segments.** `GET /api/film/data?root&path&page&at&audio&sub&can` sends frames of `kind u8, length u32, bytes`: fragmented mp4, WebVTT text, the end as JSON. The page feeds it to Media Source. Chosen over HLS because ffmpeg is held back by the browser's reading speed (no files, no guessed playlist), a jump is a new request, and picture, sound and subtitles share one clock. Subtitle files beside the film come whole from `/api/film/sub`.
- **A new stream replaces what the one before had fetched ahead**, else its subtitles would wait behind a full buffer. The last subtitle line of a film has no successor to close it: the page takes it after 250 ms.
- **A film may be hostile:** no shell (the name is one argument, with `file:` before it), only paths inside the shared folders, only the protocols `file` and `pipe`, only the containers served as video; limits on address space (640 MB), processor time and time without output; it cannot write files; `nice` 10.
- **One film at a time** for all browsers (`409 film_busy`; the page asks again by itself). It ends when the tab closes, after 90 s without anyone reading (a long pause; it starts again at play), when a game starts, and with webd, also when webd is killed. Reading a film's track list is a second, short ffmpeg (at most 20 s, usually well under one).
- Picture subtitles (PGS, VobSub) are listed but cannot be chosen: they would mean converting the picture.
- The choice of tracks is kept per film in the browser and never changes the handheld's own.

## Web app

Version 2, built 2026-12-26 from the approved mock `docs/web-companion-v2-mock.html`; what each screen does: `docs/ux/web-companion-v2.md`. Dark only. Files, served from `/a/<name>` (a fixed table in `http/assets.rs`: add a new one there and in `index.html`): `core.js` (shell, icons, dialogs, events, connection), `uploads.js`, `player.js` (what plays, the bottom bar, the output), `video.js` (the video player), `np.js` (player page, a video's page, the playlist), `music.js`, `reader.js` (EPUB, CBZ, TXT), `pages.js` (home, recent, videos, games, search, settings), `files.js` (explorer, photo viewer), `app.css`, `inter.woff2` with its licence. No framework, no build step, nothing from outside, no inline script or style; user text only goes through `textContent`.

### Device power (sleep and screen-off notices)

`daemons/pocket-webd/src/power.rs`, `assets/core.js`. The handheld cannot answer while it sleeps (suspend unloads Wi-Fi), so it says so first:

| Device | Browser shows |
| :--- | :--- |
| `awake` | nothing |
| `screen_off`, `power_save: true` | nothing; the status poll slows from 2 s to 6 s so the radio can doze |
| `sleeping` (note received, then silence) | banner **PocketOS is asleep** · `press the power button on the handheld to wake it`. Running uploads are aborted and marked `paused` (not failed), queued ones wait; the banner adds `upload paused because PocketOS went to sleep`. Polls back off 4 → 8 → 16 → 30 s (8 s fetch timeout, one request in flight), a `try now` key polls at once. |
| answers again after sleeping | **PocketOS is awake again** for 4 s; paused uploads restart from the beginning (`paused uploads are starting again`) |
| silence **without** a note (the first failed poll, or the browser's own `offline` event) | banner **disconnected from PocketOS** · `check that the handheld is on and on the same wi-fi · reconnecting on its own`; the top chip turns red and reads `disconnected · retrying in 8s` / `disconnected · reconnecting…` (shown on phones too while down; tap it to retry now); backoff 4 → 8 → 16 → 30 s, and the browser's `online` event or the tab becoming visible retries at once; **PocketOS is back** when it answers |

A `sleeping` answer after a failed poll counts as awake (stale note), and the daemon itself drops a `sleeping` state older than 15 s (wall clock) when it serves a request. The power dialog suspends during an upload too: that is the "upload paused" case.

Manual test: pair a browser, start a large upload, press the power button on the handheld: the banner and the paused upload appear within a second; wake the handheld: "awake again", the upload restarts. Turn Wi-Fi off on the handheld instead: "disconnected from PocketOS" after the first missed poll. `scripts/test-webui.sh` and `page2` of `scripts/test-companion.sh` check the notices.

### §15 coverage

| § | Status |
| :--- | :--- |
| 15.3 enable/disable, persistence, no-network / port-busy states | Done (daemon). Incognito suspend is left to the UI (see above) |
| 15.4 QR + PIN pairing, rate limiting, credential rules | Done. The "new device" toast is the UI's job via `pair_seq` |
| 15.5 network security | Done, except HTTPS (documented risk) |
| 15.6 sessions (list, revoke one/all, expiry, rotation) | Done. Single-tab takeover is not implemented. Uploads already continue whichever tab is active |
| 15.7 home | Continue, new on the card, play time; recent activity on its own page; battery and storage in Settings. Not yet: brightness, update status |
| 15.8 music | Done for the handheld's library tabs (songs, albums, artists, playlists, folders), album / artist pages, likes, playlist create / add / remove / rename / delete, transport, seek, volume, shuffle / repeat, play on the handheld or in the browser, the playlist with moving and removing. Not yet: lyrics |
| 15.9 video (P0/P1) | Library (all / folders / not finished), thumbnails from the handheld's cache or posters, in-browser player with resume, subtitles and sound tracks. Not yet: starting a video on the handheld from Videos (as an item of a list it plays there) |
| 15.10 books / photos (P1) | Shelf with handheld covers and progress, in-browser EPUB / CBZ / TXT reader, PDF in the browser viewer, photo viewer in files. The place is shared both ways ("Places") |
| 15.11 file explorer | Done for browse (whole card by default), upload, folder upload and folder drag-and-drop (the client makes the folders with `mkdir`, an existing one is fine, then uploads each file into its folder; hidden names skipped), mkdir, rename, delete, download, preview. Multi-select (download / delete) and the second card (`sd2`) added 2026-12-12. Move, copy and sorting added 2026-12-26. Not yet: archive extraction, USB roots |
| 15.12 upload manager | Done for queue, progress/speed/ETA, cancel, retry, conflict handling, size and free-space checks, atomic completion, history. Not yet: pause/resume, chunked/resumable upload, folder upload, checksum, library re-index trigger |
| 15.13 global search | Done in the page, over music, videos, books and games |
| 15.14 remote settings | Not implemented |

## Configuration (environment)

The device values are set in `S30pocket-webd`. On desktop, export the same variables that `scripts/run-desktop.sh` uses.

| Variable | Default |
| :--- | :--- |
| `POCKET_WEBD_SOCK` | `/tmp/pocket-webd.sock` |
| `POCKET_WEBD_PORT` | `8080` |
| `POCKET_WEBD_IFACE` | `wlan0` (preferred interface; else the first private IPv4) |
| `POCKET_WEBD_BIND` | unset. Forces a bind address, e.g. `127.0.0.1` for desktop testing |
| `POCKET_WEBD_EXTRA_HOSTS` | unset. Extra accepted `Host` values, comma separated |
| `POCKET_WEBD_STATE` | `$POCKET_FILES_ROOT/.pocketos/webd.state` |
| `POCKET_WEBD_ENABLE=1` | Enable at start without saving the flag |
| `POCKET_FILES_ROOT` | `/mnt/SD1`. Each root defaults to `<base>/<id>` |
| `POCKET_ROMS_DIR`, `POCKET_MUSIC_DIR`, `POCKET_VIDEO_DIR`, `POCKET_BOOKS_ROOT`, `POCKET_PHOTOS_DIR`, `POCKET_BIOS_DIR`, `POCKET_SAVES_DIR` | per-root overrides |
| `POCKET_MUSIC_SOCK` | `/run/pocket-musicd.sock` |
| `POCKET_SD2_ROOT` | unset: `/mnt/SD2`, only while mounted |
| `POCKETOS_PREFS` / `POCKETOS_RECENTS` | the handheld's settings file (its folder holds the art / thumb / reader caches; default `$POCKET_FILES_ROOT/.pocketos`) / history file (default `<card>/.pocketos/recents.tsv`, `HOME` defaulting to `/root`) |
| `POCKET_FFMPEG` | `/usr/bin/ffmpeg` |
| `POCKET_UI_STATE` | `/tmp/pocket-ui.state` |
| `POCKET_WEBD_MAX_UPLOAD_MB` / `_FREE_RESERVE_MB` / `_MAX_UPLOADS` | `8192` / `64` / `3` |
| `POCKET_WEBD_SESSION_IDLE_MIN` / `_SESSION_MAX_H` / `_MAX_SESSIONS` / `_QR_TTL` | `20160` (14 d) / `720` (30 d) / `8` / `60` |

The daemon logs to stderr. On the device that goes to `/var/log/pocket-webd.log` (tmpfs, reset at boot).

## Build, test, run

The crate must build with **Rust 1.74**, because Buildroot 2024.02.9 provides `host-rust-bin` 1.74.1. `rust-version = "1.74"` is set, and `Cargo.lock` (format v3) was resolved with `CARGO_RESOLVER_INCOMPATIBLE_RUST_VERSIONS=fallback`. If you add or bump a dependency, regenerate the lock with a recent cargo using that variable, then confirm with `cargo +1.74.1 build --locked`.

```sh
cd daemons/pocket-webd
cargo +1.74.1 test --locked                 # unit tests: sandbox, PIN/QR, rate limit, sessions, musicd parsing, QR, Range, art keys, recents / playlists parsing
cargo build --release --locked
# desktop run against the repo's file_explorer/ tree, reachable at http://127.0.0.1:8080/
POCKET_FILES_ROOT=../../file_explorer/sd1 POCKET_WEBD_BIND=127.0.0.1 POCKET_WEBD_SOCK=/tmp/pocket-webd.sock \
  POCKET_MUSIC_SOCK=/tmp/pocket-musicd.sock ./target/release/pocket-webd &
printf 'ENABLE\nSTATUS\n' | socat - UNIX-CONNECT:/tmp/pocket-webd.sock   # or any AF_UNIX client
```

Licences: `cargo deny check licenses` uses `deny.toml`. The allow-list is MIT, Apache-2.0, BSD, ISC, Zlib, BSL-1.0, Unicode-3.0 and Unlicense, all compatible with AGPL-3.0-only. Direct dependencies: axum 0.7 (MIT), tokio 1 (MIT), tokio-util (MIT), http-body-util (MIT), serde/serde_json (MIT OR Apache-2.0), libc (MIT OR Apache-2.0), qrcodegen (MIT).

Tests against the real daemons, with self-made files, private sockets and ports (on a Mac the build container must be running):

```sh
scripts/test-companion.sh [output lost sync list games film page page2 page3 page4 upload several]   # REUSE=1 skips the build; page* need Chrome
scripts/test-webui.sh       # every page at 390, 820, 1180 and 1440 px, against made-up answers
scripts/test-playtime.sh    # play time, days, marks; the same card as the unit tests of games.rs
scripts/test-hush.sh        # the UI and pocket-audio-route with this and an older pocket-musicd
```

**Install as a set:** `pocket-musicd`, `pocket-webd`, `pocketos-ui` and `pocket-audio-route` speak one protocol.

### Buildroot

- `os/package/pocket-webd/pocket-webd.mk` uses `$(eval $(cargo-package))` and `SITE_METHOD = local`. Buildroot vendors crates only in the download step, and local packages skip that step. A `PRE_BUILD` hook therefore runs `cargo vendor --locked` into `VENDOR/` and writes `.cargo/config.toml`, using the shared `$(DL_DIR)/br-cargo-home` cache exactly as the download post-process does. Only the first build needs network access.
- rsync excludes `target/`, `VENDOR/` and `.cargo/`, so desktop artifacts never reach the cross build.
- The build itself is the infrastructure's `cargo build --offline --locked --release` for `aarch64-unknown-linux-gnu` with the Buildroot gcc as linker. The size profile is set with `POCKET_WEBD_CARGO_ENV`. The install step copies only `usr/bin/pocket-webd`.
- `Config.in` selects `BR2_PACKAGE_HOST_RUSTC`, which defaults to the prebuilt `host-rust-bin`. The defconfig enables `BR2_PACKAGE_POCKET_WEBD=y`.
- `scripts/build-image.sh --fast` rebuilds only the C packages. After editing the crate or its assets, `scripts/push-dev.sh <ip> --build=webd` rebuilds it in the container and pushes it (or run `make pocket-webd-rebuild all` there, or do a full build).
- Without a host Rust toolchain (e.g. macOS), unit tests also run in the builder container with Buildroot's `output/host/bin/cargo` (aarch64 host, vendored crates in `output/build/pocket-webd-0.1.0/VENDOR`, `--offline --locked`).
