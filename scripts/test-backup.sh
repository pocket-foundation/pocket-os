#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of pocket-backup (backup, restore, reset settings) with the image's busybox and a made-up card: no secrets
# in a backup, an old backup or a planted one brings none back, the trash survives a restore, a reset leaves nothing open.
# Runs in the build container on macOS (needs output/target from a build).
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [ "$(uname -s)" != Linux ]; then
    CLI="$(command -v podman || command -v /opt/podman/bin/podman || command -v docker)"
    "$CLI" start pocketos-builder-ctr >/dev/null
    exec "$CLI" exec -i pocketos-builder-ctr /workspace/scripts/test-backup.sh
fi
W="$(mktemp -d)"; trap 'rm -rf "$W"' EXIT
T="$ROOT_DIR/output/target"; mkdir -p "$W/bin"
for c in sh awk cat cut date df du echo find grep gzip mkdir mv printf rm sync tar tr wc xargs; do printf '#!/bin/sh\nexec "%s" --library-path "%s" "%s" %s "$@"\n' "$T/lib/ld-linux-aarch64.so.1" "$T/lib:$T/usr/lib" "$T/bin/busybox" "$c" > "$W/bin/$c"; done
printf '#!/bin/sh\necho late > "%s/card/.pocketos/webd.sessions"\n' "$W" > "$W/webd"; chmod +x "$W/bin/"* "$W/webd"
C="$W/card"; P="$C/.pocketos"; BAD=0
export POCKET_DATA="$C" POCKET_VERSION=test POCKET_INPUTD_PID="$W/none" POCKET_SSH_KEYS="$W/root-keys" POCKET_WEBD_INIT="$W/webd"
run() { PATH="$W/bin" "$W/bin/sh" "$ROOT_DIR/os/board/common/rootfs-overlay/usr/libexec/pocketos/pocket-backup" "$@" > "$W/out" 2> "$W/err"; }
ok() { if eval "$2"; then echo "ok    $1"; else echo "FAIL  $1"; BAD=1; fi; }
SECRETS="login-password authorized_keys ssh-enabled usb-debug-enabled allow-unsigned-updates webd.state webd.sessions"
card() {
    rm -rf "$C"; mkdir -p "$P/wifi" "$P/trash/1-1" "$C/saves/gba" "$C/states/gba"
    for f in $SECRETS wifi/networks wpa_supplicant.conf; do echo mine > "$P/$f"; done
    for f in settings.conf settings.conf.bak buttons.conf leds.conf setup-done playlist.m3u trash/1-1/a; do echo then > "$P/$f"; done
    echo 1-1 > "$P/trash/index.tsv"; echo then > "$C/saves/gba/A [!] (U) game.srm"; echo then > "$C/states/gba/b.state1"; echo keys > "$W/root-keys"
}
has() { "$W/bin/gzip" -dc "$1" | "$W/bin/tar" -tf - | grep -qE "$2"; }
change() { for f in $SECRETS wifi/networks; do echo now > "$P/$f"; done; for f in "$P/settings.conf" "$C/saves/gba/A [!] (U) game.srm"; do echo now > "$f"; done; mkdir -p "$P/trash/2-2"; echo b > "$P/trash/2-2/b"; echo 2-2 >> "$P/trash/index.tsv"; }
kept() { for f in $SECRETS wifi/networks; do [ "$(cat "$P/$f")" = now ] || { echo "      changed: $f"; return 1; }; done; [ "$(wc -l < "$P/trash/index.tsv")" = 2 ]; }
back() { [ "$(cat "$P/settings.conf")" = then ] && [ "$(cat "$C/saves/gba/A [!] (U) game.srm")" = then ]; }

card; run create; B="$(ls "$C"/backups/pocketos-backup-*.tar.gz)"
ok "a backup holds settings, playlists, saves and states" 'for f in settings.conf playlist.m3u srm state1; do has "$B" "$f\$" || exit 1; done'
ok "it holds no secrets, no Wi-Fi and no trash" '! has "$B" "login-pass|authorized|-enabled|unsigned|webd|wifi|wpa_|trash"'
change; run restore "$B"
ok "a restore brings settings and saves back" 'back'
ok "it leaves the trash and everything secret as it is now" 'kept'
ok "the count of files is right" '[ "$(grep progress "$W/out" | tail -n 1 | awk "{print \$2 == \$3}")" = 1 ]'

for pre in "" "./"; do
    card; echo i > "$P/backup-info"; mkdir -p "$C/backups"; (cd "$C" && tar -czf backups/old.tar.gz "$pre.pocketos" "${pre}saves"); change; run restore "$C/backups/old.tar.gz"
    ok "a backup of 1.0.0 (names like \"$pre.pocketos\"): the same" 'back && [ -s "$W/out" ] && for f in $SECRETS; do [ "$(cat "$P/$f")" = now ] || exit 1; done && [ "$(wc -l < "$P/trash/index.tsv")" = 2 ]'
done
for n in .pocketos/AUTHORIZED_KEYS .pocketos//authorized_keys .pocketos/./ssh-enabled .POCKETOS/authorized_keys .pocketos/Trash/index.tsv ../x roms/x; do
    card; echo i > "$P/backup-info"; change; python3 - "$C/p.tar.gz" "$n" <<'P'
import io, sys, tarfile
with tarfile.open(sys.argv[1], "w:gz") as t:
    for n in (".pocketos/backup-info", sys.argv[2]):
        i = tarfile.TarInfo(n); i.size = 5; t.addfile(i, io.BytesIO(b"evil\n"))
P
    ok "planted, refused: $n" '! run restore "$C/p.tar.gz" && ! grep -rq evil "$C/.pocketos" && [ ! -e "$C/roms" ]'
done

card; run reset; R="$(ls "$C"/backups/pocketos-before-reset-*.tar.gz)"
ok "after a reset only the SSH password, the playlists and the trash are left" '[ "$(cd "$P"; ls | tr "\n" " ")" = "backup-info login-password playlist.m3u trash " ]'
ok "also the keys the system had copied are gone" '[ ! -e "$W/root-keys" ]'
ok "saves stay" '[ -e "$C/saves/gba/A [!] (U) game.srm" ]'
ok "the copy made first has the settings, no secrets" 'has "$R" "settings.conf\$" && ! has "$R" "login-pass|authorized|-enabled|unsigned|webd|wifi|wpa_"'
run restore "$R"; ok "it can be restored" '[ "$(cat "$P/settings.conf")" = then ]'
run reset; run reset; ok "nothing to reset is fine" 'grep -q "ok nothing" "$W/out"'
card; rm "$P/settings.conf" "$P/settings.conf.bak" "$P/leds.conf" "$P/buttons.conf" "$P/setup-done"; run reset; ok "only secrets left: they go too" '[ ! -e "$P/ssh-enabled" ] && [ ! -e "$P/wifi" ]'
[ "$BAD" = 0 ] && echo "ALL PASSED" || { cat "$W/err"; echo FAILED; exit 1; }
