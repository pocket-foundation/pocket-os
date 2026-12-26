#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Tests S06pocket-growroms: which cards get formatted on start, and which never.
# mount, mkfs and sgdisk are stand-ins that work on a folder: no real disk is touched.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
S06="$ROOT_DIR/os/board/common/rootfs-overlay/etc/init.d/S06pocket-growroms"
W="$(mktemp -d)"; trap 'rm -rf "$W"' EXIT
mkdir "$W/bin"
stub() { cat > "$W/bin/$1"; chmod +x "$W/bin/$1"; }
# $T/fs is what is on the partition; mounted = $T/mnt links to it.
stub mount <<'E2'
#!/bin/sh
case "$*" in *remount*|*tmpfs*) exit 0 ;; esac
if [ -s "$T/flaky" ]; then n=$(cat "$T/flaky"); [ "$n" -gt 0 ] && { echo $((n - 1)) > "$T/flaky"; exit 1; }; fi
[ ! -f "$T/broken" ] || exit 1
rmdir "$T/mnt" 2>/dev/null; ln -s "$T/fs" "$T/mnt"
E2
stub umount <<'E2'
#!/bin/sh
case "$1" in *stash) rm -rf "$1"; mkdir "$1" ;; *) rm "$T/mnt" && mkdir "$T/mnt" ;; esac
E2
stub mkfs.exfat <<'E2'
#!/bin/sh
echo x >> "$T/formatted"; rm -rf "$T/fs"
[ ! -f "$T/cut" ] || { touch "$T/broken"; kill -9 $PPID; exit 1; }
mkdir "$T/fs"; rm -f "$T/broken"
E2
stub sgdisk <<'E2'
#!/bin/sh
[ "$1" != -i ] || echo "First sector: 4096 (at 2.0 MiB)"
E2
for c in partx sleep sync; do printf '#!/bin/sh\nexit 0\n' > "$W/bin/$c"; chmod +x "$W/bin/$c"; done

N=0; BAD=0
ok() { N=$((N + 1)); if eval "$2"; then :; else BAD=$((BAD + 1)); echo "FAIL: $NAME: $1"; ls -A "$T/fs" "$T/run" 2>/dev/null | head -20; fi; }
card() { NAME="$1"; export T="$W/$1"; mkdir -p "$T/fs" "$T/mnt" "$T/boot" "$T/run"; echo "MemAvailable: 800000 kB" > "$T/mem"; }
new() { echo seed > "$T/fs/.pocketos-seed"; mkdir -p "$T/fs/cores"; echo core > "$T/fs/cores/a.so"; }
used() { echo old > "$T/fs/.pocketos-expanded"; mkdir -p "$T/fs/roms"; echo save > "$T/fs/roms/mine"; }
start() { PATH="$W/bin:$PATH" POCKET_GROW_TEST=1 POCKET_RUN="$T/run" POCKET_BOOT="$T/boot" POCKET_DATA="$T/mnt" POCKET_DISK="$T/disk" \
    POCKET_MEMINFO="$T/mem" "${TEST_SH:-sh}" "$S06" start >/dev/null 2>&1 || true; }
reboot() { if [ -L "$T/mnt" ]; then rm "$T/mnt"; mkdir "$T/mnt"; fi; rm -rf "$T/run"; mkdir "$T/run"; start; }
formatted() { [ -f "$T/formatted" ]; }
err() { [ -f "$T/run/card-error" ]; }

card new; new; start
ok "a new card is formatted, cores kept, marked" 'formatted && [ "$(cat "$T/fs/cores/a.so")" = core ] && [ -f "$T/fs/.pocketos-expanded" ] && [ ! -f "$T/fs/.pocketos-seed" ] && ! err'
ok "no leftover state" '[ ! -f "$T/boot/pocket-expand" ]'
rm "$T/formatted"; reboot; ok "only once" '! formatted && ! err'
card copied-first; new; mkdir -p "$T/fs/roms/gb"; echo game > "$T/fs/roms/gb/g"; start
ok "files copied before the first start survive" 'formatted && [ "$(cat "$T/fs/roms/gb/g")" = game ]'
card copied-too-much; new; echo game > "$T/fs/g"; echo "MemAvailable: 100000 kB" > "$T/mem"; start
ok "no room in memory: not formatted" '! formatted && [ -f "$T/fs/g" ] && [ -f "$T/fs/.pocketos-seed" ] && ! err'
card used; used; start;                 ok "a used card is kept" '! formatted && [ -f "$T/fs/roms/mine" ] && ! err'
card used-unreadable; used; touch "$T/broken"; start
ok "a used card that can't be read is never formatted" '! formatted && [ -f "$T/fs/roms/mine" ] && err'
rm "$T/broken"; reboot;                 ok "and works again once readable" '! formatted && ! err && [ -f "$T/mnt/roms/mine" ]'
card used-slow; used; echo 9 > "$T/flaky"; start; ok "a slow card gets more tries" '! formatted && ! err && [ -f "$T/mnt/roms/mine" ]'
card marker-gone; used; rm "$T/fs/.pocketos-expanded"; start
ok "a lost marker is not a new card" '! formatted && [ -f "$T/fs/roms/mine" ] && [ -f "$T/fs/.pocketos-expanded" ]'
card new-unreadable; new; touch "$T/broken"; start; ok "a new card that can't be read is reported" '! formatted && err'
card cut; new; touch "$T/cut"; start
ok "power cut while formatting leaves a note" '[ -f "$T/boot/pocket-expand" ] && [ -f "$T/broken" ]'
rm "$T/cut"; reboot;                    ok "the next start finishes it" '[ -f "$T/fs/.pocketos-expanded" ] && [ ! -f "$T/boot/pocket-expand" ] && ! err'
echo save > "$T/fs/mine"; touch "$T/broken"; rm "$T/formatted"; reboot
ok "and never formats again" '! formatted && err && [ -f "$T/fs/mine" ]'
card cut-late; used; rm "$T/fs/.pocketos-expanded"; echo formatting > "$T/boot/pocket-expand"; start
ok "cut after the format: files kept, note cleared" '! formatted && [ -f "$T/fs/roms/mine" ] && [ ! -f "$T/boot/pocket-expand" ]'
echo "$((N - BAD)) of $N passed"; [ "$BAD" = 0 ]
