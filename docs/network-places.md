# Network places: SMB and FTP in Files

Status: built 2026-12-12; LAN discovery added the same day; SMB always connects at the server root (user decision 2026-12-12) (see "Discovery: what was tested"). Tested on the desktop against Samba 4.23 and vsftpd containers. On the device (aarch64 Buildroot build), the helper was tested against the same servers over Wi-Fi: save, list, download, upload and the stream bridge all worked, with about 1.1 MB/s on both protocols, which is the Wi-Fi's limit. The chip-bound key (`x1`) comes from `sunxi_serial` in `/sys/class/sunxi_info/sys_info`.

Files → `network` tab. You save SMB and FTP servers (typed, or found with `find on this network…`), browse them in the same list as the card, copy files and folders to the card, upload from the card, and open songs, books, pictures and videos.

## Pieces

| Piece | Where | Job |
| --- | --- | --- |
| `pocket-netfs` (Rust, 1.74) | `daemons/pocket-netfs/` | A one-shot CLI. It is never a daemon. The UI starts one subcommand per user action and reads tab-separated lines from its stdout. |
| libsmb2 6.2 (C, LGPL-2.1+) | `os/package/libsmb2/` | The SMB2/3 client. NTLMSSP only, no Kerberos. It is linked dynamically through hand-written FFI (`src/smb.rs`). |
| FTP | `daemons/pocket-netfs/src/ftp.rs` | A small FTP client written in the crate: passive mode only (EPSV, then PASV), `TYPE I`, MLSD with a Unix `LIST` fallback, `SIZE`, `REST`, `STOR`, `RNFR`/`RNTO`. |
| Discovery | `daemons/pocket-netfs/src/discover.rs`, `mdns.rs`, `netbios.rs` | `discover`: mDNS, WS-Discovery and NetBIOS packets written by hand on `std::net::UdpSocket`. No new crates. |
| UI | `frontend/src/domains/files/files_rnet*.c`, `files_netfs.c`, `files_xfer_net.c`, `files_rpics.c` | The tab, the nearby list (`files_rnet_disc.c`), the add/edit form, remote browsing, transfers and opening files (`files_rpics.c`: pictures, songs and books without the transfer panel). |
| Remote pictures seam | `frontend/src/core/remote_pics.{c,h}` | The server folder's picture list, per-picture fetch state, fetch order and cache trim, shared by Files (fills it) and Photos (steps through it). |

### Why libsmb2 over FFI

- **pavao** wraps libsmbclient, which pulls in most of Samba (tens of MB, plus Python and Perl at build time in Buildroot). That is too heavy for the rootfs slot.
- **The pure-Rust `smb2` / `smb-rs` crates** are young. They need newer Rust than 1.74, and they lack signing or dialect coverage that real NAS boxes need.
- **libsmb2** is small (about 300 KB), has no dependencies, and handles SMB 2.02 to 3.1.1 with signing. VLC, Kodi and several iOS file managers use it.
  - Buildroot 2024.02 has no package for it, so `os/package/libsmb2` adds one (cmake-package, GitHub tag `libsmb2-6.2`).
  - The FFI covers about 20 synchronous functions.

The crate's Rust dependencies are `libc`, `sha2` and `chacha20poly1305` (MIT/Apache-2.0). `zeroize` is pinned to 1.8.1 because 1.9 needs the 2024 edition.

## pocket-netfs protocol

```
save                      stdin key=value: id proto name host share user password keep_password  -> ok <id>
forget <id>               -> ok
ls <id> <path>            -> e <d|f> <size> <mtime> <name> ... ok <count>
test <id>                 -> ok <count>
test                      stdin key=value: proto host share user password (or id keep_password=1) -> ok <count>
get <id> <remote dir> <card dir> [--dry-run] [--policy p] -- <names...>
put <id> <card dir> <remote dir> [--dry-run] [--policy p] -- <names...>
serve <id> <path>         -> url http://127.0.0.1:<port>/<token>/<name>
discover [--secs n]       -> srv <proto> <ipv4> <port> <name> <kind> ... ok <count>
shares                    stdin key=value: host user password (or id keep_password=1) -> s <name> <comment> ... ok <count>
```

- **Transfer lines:** `plan`, `file`, `prog`, `ask <name> <dir>`, `ferr`, `done` and `err`.
  - On `ask`, the UI answers with one line on stdin: `skip`, `keep` or `replace`.
  - Files arrive under `.pocketos-part-<name>` and are renamed only when complete. Files hides those names.
- **Cancel:** SIGTERM. The partial file is deleted and the exit code is 130.
- **`discover`** (default 4 s, 1 to 15): runs only when the user picks `find on this network…`. It sends three queries at the start and once more at 1.2 s, listens until the deadline and exits.
  - **mDNS:** one PTR query for `_smb._tcp.local` and `_ftp._tcp.local` to 224.0.0.251:5353, from an ephemeral port. That makes it a "legacy unicast" query, so mDNSResponder and Avahi answer straight to our port and 5353 is never bound. PTR, SRV (port), A and TXT records are read from the answer and additional sections. The name is the service instance name. The kind comes from the `_device-info` `model=` TXT when the responder adds it: `Mac…` gives `mac`, NAS vendors give `nas`, and Samba's own models (`MacSamba`, `Xserve`) give nothing.
  - **WS-Discovery:** a SOAP `Probe` for `wsdp:Device` to 239.255.255.250:3702. A `ProbeMatch` whose types include `Computer` counts as an SMB host on 445 (printers are skipped). Its kind is `windows`, unless its NBSTAT reply shows Samba's all-zero MAC (Linux hosts run `wsdd` too).
  - **NetBIOS:** a broadcast name query for `*` to each interface's subnet broadcast on UDP 137. Every host found by WS-Discovery or NetBIOS gets one unicast node-status query (NBSTAT) for its computer name. A NetBIOS-only host is listed when it has the file-server name (suffix 0x20).
  - **Output:** one `srv` line per protocol and IPv4 address, printed as soon as it is known. A host without a name waits up to 0.8 s for its NBSTAT, then shows its address. A line is printed again when the name or kind gets better, and the UI keys rows on protocol + address. SIGTERM stops it at once (`err cancel`, exit 130).
- **`shares`:** connects to `IPC$` and calls srvsvc NetrShareEnum (level 1) through libsmb2's `smb2_share_enum_async`, driven with `poll()` because libsmb2 has no sync call for it (`src/smb_shares.rs`, 15 s limit). Only disk shares are listed. `IPC$`, printers and hidden or admin shares (ending in `$`) are skipped. The password comes on stdin. When editing a saved server without retyping it, `id=` + `keep_password=1` use the saved one.
- **`test` (no id):** checks the add / edit form's values without saving anything (`src/check.rs`). The password comes on stdin only, and every stdin line and value is overwritten before it is freed. SMB connects to the share and opens the folder inside it (`media/movies`); with no share it logs in and lists the shares. FTP logs in and lists the folder (or the login folder). `ok <count>` is the number of entries (shares, for SMB without a share). The whole test stops after 15 s (`err timeout`), and SIGTERM stops it at once, even inside a blocking libsmb2 call (`err cancel`, exit 130). When editing a saved server whose password was not retyped, `id=` + `keep_password=1` use the saved one.
- **SMB without a share** (`src/smb_root.rs`): the place's root lists the server's disk shares as folders (the same NetrShareEnum as `shares`, same filters). Below it, the first path part is the share: `ls s7 /media/movies` opens share `media`, folder `movies`. `get`, `put`, `serve` and `test` use the same mapping, so downloads, uploads and streaming work in every share. Nothing can be written into the root itself (`ferr … denied`). The form no longer asks for a share (user decision 2026-12-12: SMB always connects at the root) and saves SMB servers with an empty share. A server saved earlier with a share still opens in that share until it is edited and saved again. The `shares` subcommand stays for the CLI; the UI no longer calls it.
- **FTP folder:** a folder without a leading `/` starts at the login folder (`Music` is `<login folder>/Music`); `/srv/media` is absolute.
- **Error codes:** `auth`, `nopass`, `noshare`, `notfound`, `denied`, `refused`, `timeout`, `unreachable`, `lost`, `nospace`, `exists`, `proto`, `noserver`. `nf_why()` turns them into lowercase copy.

## Saved servers and passwords

- **Where:** `<card>/.pocketos/netfs.conf` (`$POCKET_NETFS_CONF`), mode 0600, written atomically and only by `pocket-netfs`. The UI reads the file to draw the list, but never reads the password field.
- **Encryption:** each password is encrypted with XChaCha20-Poly1305. The key is SHA-256 of a version label and the SoC chip id, read from `/sys/class/sunxi_info/sys_info`, the SID nvmem or `/proc/cpuinfo`. The chip id is not stored on the card.
  - A copied card, or a card read on a computer, does not reveal the passwords.
  - Moving the card to another handheld makes the UI ask for each password again (`nopass`).
- **No chip id:** if no chip id can be read (the desktop preview, or an unknown kernel), a random `netfs.key` next to the list is used instead. That only hides the password from casual reading, because the key travels on the same card.
- **The limit:** root on the handheld can always recover the passwords. The handheld has to log in without asking, so it must be able to decrypt them.
- **In the UI:** the typed password lives only in the form buffer, is sent once on the helper's stdin (never on a command line), and is wiped when the form closes. The form shows `saved · encrypted` and never shows the password back.

## UI

- **Tabs:** `local | network | companion`. The web companion moved unchanged to its own tab, and Control Center → companion opens it there.
- **Network tab:** saved servers (globe icon, name, `smb · host/share · user`), `find on this network…` and `add server…`.
  - `A` connects and `X` edits.
  - With Wi-Fi off, the tab shows an empty state with a `turn on wi-fi` key. It opens Settings → connections → wi-fi through `open_request` (`DOMAIN_SETTINGS`, `"wifi"`).
  - Nothing connects until you pick a server, and nothing searches until you pick `find on this network…`.
- **Nearby list** (`find on this network…`, crumb `Files / nearby`):
  - `A` starts one `pocket-netfs discover`. The helper's lines are read as they come: the job worker wakes the main loop once per line (`NF_JOB_LINES`, `nf_job_read`), and nothing polls or redraws on a timer. The status line reads `searching… N found`, then `N found`.
  - Rows are one per host (by address): name, then `smb · 192.168.1.28 · mac` (`:port` when it is not the default, kind when known, `saved` when it matches a saved server by protocol, address or name, and port). A host that answers both SMB and FTP is one row reading `smb · ftp · <address>`; `A` on it opens a small panel `open <name> with` with `smb` (focused) and `ftp` keys (`Left`/`Right`, `A` open, `B` cancel). The hint bar meta shows the position, `1 / N` (2026-12-13).
  - `B` stops the search at once (SIGTERM) and goes back to the servers, with the cursor where it was. `L1`/`R1` stop it and switch tabs. When the search ends, a `search again` row is added. Results are not kept between visits, and a search never repeats by itself.
  - `A` on a saved row connects to that saved server. On a new row it stops the search and opens the add form with protocol, name and address (`host:port` when the port isn't the default) filled in, and the cursor on `user`. After the password, the cursor goes to `save`. Saving it returns to the server list.
  - **No result:** `no servers found`. The text says that some computers don't announce themselves (Windows needs network discovery on, macOS needs file sharing on). It has two keys, `search again` and `add by address`.
  - **Failure:** `the search didn't work` with the reason and a `try again` key.
- **Form:** protocol (smb/ftp, `Left`/`Right`), name, address (`host` or `host:port`), folder (ftp only, empty means the login folder; smb has no share or folder row: it always opens at the server root, which lists the shares), user (`DOMAIN\user` works for smb; empty means guest or anonymous), password. Then a key row: `save` (the primary key), `test connection`, and `forget server` (edit only, press twice); `Left`/`Right` move along it. Text is typed on the shared OSK.
  - **Required fields:** name and address. A keyboard only opens with `A` on a row: `save` never opens one. When something is missing, each missing row reads `required` in the error ink, focus goes to the first one, and a toast says `fill in name and address to save`. A row loses its mark once it is filled. `test connection` checks the same way, without the name (`fill in address to test`).
  - **From the nearby list:** the name is the discovered name (or the address, when the host had none), so `save` works right after the password.
- **Test connection:** runs `pocket-netfs test` as a background job (`NF_JOB_INPUT`, `files_rnet_test.c`) with the typed values; nothing is saved and the UI never blocks. The status sits to the right of the form's title: `testing connection…` (the key reads `testing…`; `B` stops it with SIGTERM and keeps the form open), then `connected · 12 items in media/movies` (`… in the login folder` for ftp, `connected · 3 shares` for smb) in the green ok ink, or `can't connect · <nf_why reason>` in the error ink with `A` to retry. Everything typed stays. Changing any value clears the status. Snapshot mode never touches the network: the test succeeds with 12 items, and `POCKETOS_SNAP_TEST=fail|testing` shows the other states.
- **SMB:** the server opens on its shares. `upload here` is dimmed there and says `open a share first: uploads go inside a share`.
- **Browsing:** the same rows, sorting, icons and edge scrolling as the card. The listing runs in the background, and the screen shows `connecting to <name>…`, then the rows or `can't connect to <name>` with `A` to retry. The crumb chip shows the globe and the server's name.
- **File ops on a server:** `open`, `copy`, `select all` and `upload here`.
  - **Download:** copy holds the items. `download here` in any folder on the card copies them there.
  - **Upload:** copy on the card, then `upload here` on the server. Upload is always a copy, never a move.
  - **What you see:** the usual progress panel (`downloading` / `uploading`), cancel, the name-clash dialog and the results sheet.
- **Opening a file:**
  - **Video streams:** `pocket-netfs serve` is a localhost HTTP bridge with byte ranges, a random token, and one server connection per request. libmpv plays `http://127.0.0.1:…`, so seeking works.
    - The bridge exits when the UI closes its stdin (when the next stream starts, or when the UI exits), or after 10 minutes with no request.
  - **Pictures** (2026-12-12, user complaint: "why does the photo viewer download, and why can't it go to the next photo"): no transfer panel. Files hands Photos the folder's pictures in the order Files listed them through `core/remote_pics.h` (Photos never includes Files headers) and pushes Photos; the viewer opens at once on the picked one.
    - **Fetching** (`files_rpics.c`): one `pocket-netfs get <id> <folder> <cache> --policy replace -- <name>` at a time, in its own process with its own reader thread (never the shared listing job), into `<card>/.pocketos/netfs-cache/v<n>/`. When it ends the thread wakes the main loop with an SDL user event; nothing polls on the main thread.
    - **Order** (`rp_pump`, run only while the viewer draws): the picture on screen first, then (once it has arrived or failed) the next one in the step direction, then the previous one. Stepping more than one past a picture still arriving stops that fetch (SIGTERM) so the one on screen comes first.
    - **Cache:** only the pictures within ±2 of the one on screen stay on the card (at most 5 files); the rest are deleted as you step. The whole folder is deleted when the viewer closes, when the server is left, when another file is opened from a server, and when the UI exits. A fetch still running then gets SIGTERM: the helper deletes its partial file, the reader thread removes what is left and sends SIGKILL after 5 s.
    - **Screen:** a picture still arriving shows the viewer's own `loading`; a failed fetch shows `can't load this photo` and the `nf_why` reason, and `Left`/`Right` step past it (it is fetched again when you come back after moving more than 2 away). Server pictures are not added to Recent activity.
    - **Snapshot mode:** `POCKETOS_SNAP_RPICS=<local folder>` makes Home → photos open the viewer as if on a server folder holding those pictures, with no network and nothing copied or deleted; `POCKETOS_SNAP_RPICS_MODE=loading|fail` shows the other states. (Browsing a real saved server in snapshot mode still lists and fetches from it, into the snapshot's throwaway prefs folder.)
    - **Tested (desktop, 2026-12-12):** the real UI (snapshot key driver) against the Samba and vsftpd containers: the viewer opened at once on `2 / 5`, `Right` showed `3 / 5`, `B` returned to Files on the same folder. A wrapper around the helper logged the fetch order `pic2, pic3, pic1, pic4, pic5, pic6` while stepping right (FTP, stepping left: `pic3, pic4, pic2, pic1`). With the helper throttled, the viewer showed `loading`, and on exit the helper was gone and `netfs-cache` was empty.
  - **Songs and books:** fetched the same quiet way into `netfs-cache/open/` (one file, replaced by the next one) with an `opening <name>…` toast and no panel, then opened if Files still shows that folder; a failure is a toast with the reason. `pocket-musicd` decodes only local files, so audio can't stream. Snapshot mode passes `--dry-run` and says `snapshot mode: copied nothing, opened nothing`.
  - **ROMs and other files:** you are asked to copy them to the card first.
- **SD2:** the `sd2` row is shown only while a card is mounted on `/mnt/SD2` (`/proc/mounts`). On the desktop the rule is "the `$POCKET_SD2_ROOT` folder exists". The check runs on entering Files and on going back to the drives. There is no polling, and no SD2 hotplug path exists in the rootfs.

## Testing (desktop)

```
docker run -d --name pocketos-test-smb -p 1445:445 -e ACCOUNT_pocket=secret123 -e UID_pocket=1000 \
  -e 'SAMBA_VOLUME_CONFIG_media=[media]; path=/shares/media; valid users = pocket; read only = no; force user = pocket' \
  -v "$SHARE:/shares/media" ghcr.io/servercontainers/samba:latest
docker run -d --name pocketos-test-ftp -p 2121:21 -p 21100-21110:21100-21110 \
  -e 'USERS=pocket|secret123|/ftp/pocket|1000' -e MIN_PORT=21100 -e MAX_PORT=21110 \
  -v "$SHARE:/ftp/pocket" delfer/alpine-ftp-server:latest
```

- Build the CLI against a local libsmb2 with `POCKET_SMB2_LIB_DIR=<prefix>/lib cargo build --release`. The UI finds `../daemons/pocket-netfs/target/release/pocket-netfs` or `$POCKET_NETFS`.
- Snapshot mode passes `--dry-run` (the server is read, nothing is written), and `POCKET_NETFS_THROTTLE_BPS` slows a transfer down for screenshots.
- Snapshot mode never searches the network. `find on this network…` shows a fixed list of five hosts. `POCKETOS_SNAP_DISC=searching|empty|fail` shows the other states.
- `discover` can be tested with mDNS from a Mac without turning on file sharing: `dns-sd -R "Test NAS" _smb._tcp local 1445` advertises the Samba container until the command is stopped. The Samba container itself can't be found by discovery: multicast and broadcast don't cross the container VM.

## Test connection and share-less SMB: what was tested (2026-12-12)

Desktop (macOS) against the Samba and vsftpd containers above, CLI `pocket-netfs test` with the form's values on stdin:

| Case | Result |
| --- | --- |
| smb right password, `media` / `media/Music` | `ok 4` / `ok 2`, under 1 s |
| smb no share | `ok 1` (the share list) |
| smb wrong password | `err auth` (STATUS_LOGON_FAILURE) |
| smb wrong share / missing folder | `err noshare` / `err notfound` |
| smb dead host (192.168.1.253) | `err timeout` after 11 s (libsmb2's 10 s) |
| smb closed port | `err refused` |
| handheld (aarch64, Wi-Fi) against the same containers | right password `ok 4`, no share `ok 1`, wrong password `auth`, wrong share `noshare`, ftp `ok 4` / `auth`, dead host `unreachable` (socket errno 113) after 9 s |
| ftp right password, login folder / `Music` | `ok 4` / `ok 2` |
| ftp wrong password / missing folder | `err auth` (530) / `err notfound` (550) |
| ftp dead host | `err unreachable` |
| SIGTERM during a dead-host test | `err cancel`, exit 130, at once |
| edit with the saved password (`id` + `keep_password=1`) | `ok 4`; a server saved with a wrong one gives `err auth` |

SMB without a share: `ls /` listed `media`, `ls /media/Music` the files, `get` from `/media/Music` downloaded the file, `put` into `/` failed with `denied` while `put` into `/media/Documents` worked, `get --dry-run -- media` planned the whole share, and `serve /media/Music/…` answered a range request with 206. A saved server with the share `media` listed and tested as before. The form's states were checked with snapshots; the UI job path is the same as the share picker's (`NF_JOB_INPUT`), so the UI itself was not driven against the live containers.

## Discovery: what was tested (2026-12-12)

- **Desktop (macOS, Wi-Fi):**
  - An Ubuntu host running Samba + `wsdd` was found over both WS-Discovery and NetBIOS, as `TONY-UBUNTU` with no kind. It was labelled `windows` until the Samba zero-MAC check was added.
  - `dns-sd -R` services on the Mac were found over mDNS with their SRV ports (`smb … 1445`, `ftp … 2121`).
  - `shares` listed `media` on the Samba container. A wrong password gave `auth`, a guest login on the Ubuntu host gave `auth` (access denied), and an address with nothing on it gave `timeout`.
  - The UI's line streaming and cancel were checked with a small harness linked against the UI objects: rows arrived at about 0.3 s, the job ended at about 4.3 s, and B-style cancel left no helper running.
- **Handheld (aarch64, Wi-Fi):** `pocket-netfs discover` took 4.0 s and found the Ubuntu host, plus the Mac's `dns-sd` test services over mDNS (multicast works over the XR829 link). `shares` against the Mac's Samba container listed `media`. SIGTERM stopped it with exit 130.
- **Not tested:** a real Windows 10/11 machine and a real NAS (Synology / QNAP) were not on the network. The macOS file-sharing `_device-info` kind (`mac`) is covered by a unit test, not by a real Mac with sharing on. The nearby screens on the handheld were not driven with keys (see Open).

## Open

- Driving the network tab on the device itself (keys, screen) was not tested: injected input doesn't wake the screen once it is off. The CLI was tested on the device, and the UI was tested on the desktop.
- Discovery is IPv4 only and sends on the default multicast interface. A host that announces only over IPv6 is not listed.
- A host that answers both SMB and FTP shows two rows (one per protocol).
- Audio can't stream, because `pocket-musicd` decodes local files only. Songs are fetched to the cache first (quietly, no panel). While a song or book is arriving, the hint bar shows `[B] Stop Opening`: `B` stops the helper (partial file removed) and toasts `stopped opening`.
- Leaving Photos any way (`B`, `HOME`, the app switcher) ends a server-picture session: `shell_tick` closes it as soon as Photos is no longer the current screen, which stops a fetch in flight and deletes the cached copies.
- FTPS / SFTP / WebDAV are not supported.
- Streamed videos stay out of Recent Activity (the bridge URL is good for one session only), and their title is percent-decoded (`media_video.c`).
