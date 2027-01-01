#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of pocket-bootlogo: which start picture on the BOOT partition is replaced, and what a power cut leaves.
set -euo pipefail
cd "$(dirname "$0")/.."
O=os/board/common/rootfs-overlay; TOOL=$O/usr/libexec/pocketos/pocket-bootlogo; NEW=os/board/tui-brick-pro/bootlogo.bmp
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
fail() { echo "FAIL: $*"; exit 1; }
mkdir -p "$D/bin" "$D/run"
for c in mount logger; do printf '#!/bin/sh\necho "%s $*" >> "%s/calls"\n' $c "$D" > "$D/bin/$c"; done
command -v sha256sum >/dev/null || printf '#!/bin/sh\nexec shasum -a 256 "$@"\n' > "$D/bin/sha256sum"
command -v flock >/dev/null || printf '#!/bin/sh\n[ ! -f "%s/locked" ]\n' "$D" > "$D/bin/flock"
[ -f "$D/bin/flock" ] || printf '#!/bin/sh\n[ ! -f "%s/locked" ]\n' "$D" > "$D/bin/flock"
chmod +x "$D"/bin/*
run() { PATH="$D/bin:$PATH" POCKET_BOOT="$D/boot" POCKET_RUN="$D/run" POCKET_BOOTLOGO="$NEW" POCKET_BOOTLOGO_NOTE="$D/lib/note" sh "$TOOL" > "$D/out" 2>&1; }
fresh() { rm -rf "$D/boot" "$D/lib" "$D/calls" "$D/locked"; mkdir -p "$D/boot"; echo kernel > "$D/boot/kernel.bin"; echo a > "$D/boot/pocket-slot"; : > "$D/calls"; }
is_new() { cmp -s "$NEW" "$D/boot/bootlogo.bmp"; }
old() { git show 933341b:$NEW > "$D/boot/bootlogo.bmp"; }
if ! git cat-file -e 933341b:$NEW 2>/dev/null; then echo "test-bootlogo: skipped, the old picture is not in this history"; exit 0; fi

grep -q "^$(shasum -a 256 $NEW | cut -d' ' -f1)$" "$TOOL" || fail "the present picture is missing in SHIPPED: the next one could not replace it"
[ "$(wc -c < $NEW | tr -d ' ')" = 2359350 ] || fail "another size than all pictures before: it can't be written in place"

fresh; old; inode=$(ls -i "$D/boot/bootlogo.bmp" | awk '{print $1}'); run || fail "stopped with an error"
is_new || fail "the old picture stayed"
[ "$(ls -i "$D/boot/bootlogo.bmp" | awk '{print $1}')" = "$inode" ] || fail "not written in place"
[ ! -e "$D/lib/note" ] || fail "the note stayed"
[ "$(cat "$D/boot/kernel.bin" "$D/boot/pocket-slot" | tr '\n' ' ')" = "kernel a " ] && [ "$(ls "$D/boot" | wc -l | tr -d ' ')" = 3 ] || fail "another file changed"
[ "$(grep -c '^mount' "$D/calls")" = 2 ] && tail -n 2 "$D/calls" | grep -q 'remount,ro' || fail "the partition stays open for writing"

: > "$D/calls"; run; ! grep -q '^mount' "$D/calls" || fail "the next start writes again"

fresh; old; printf 'mine' | dd of="$D/boot/bootlogo.bmp" bs=1 seek=5000 conv=notrunc 2>/dev/null; cp "$D/boot/bootlogo.bmp" "$D/own"; run
cmp -s "$D/own" "$D/boot/bootlogo.bmp" && ! grep -q '^mount' "$D/calls" || fail "somebody's own picture was replaced"
fresh; echo small > "$D/boot/bootlogo.bmp"; run; [ "$(cat "$D/boot/bootlogo.bmp")" = small ] || fail "a picture of another size was replaced"
fresh; run; [ ! -e "$D/boot/bootlogo.bmp" ] || fail "a picture appeared where there was none"

# The power goes after a part: neither the old nor the new one, but the note is there
fresh; old; dd if=$NEW of="$D/boot/bootlogo.bmp" bs=64k count=11 conv=notrunc 2>/dev/null; mkdir "$D/lib"; : > "$D/lib/note"; run
is_new && [ ! -e "$D/lib/note" ] || fail "a half picture stays after a power cut"

fresh; old; : > "$D/locked"; run; ! is_new && [ ! -e "$D/lib/note" ] || fail "written while an update is at work"
fresh; old; echo 0 > "$D/boot/pocket-boot-try"; run; ! is_new || fail "written while a switch is waiting"

fresh; old; chmod 444 "$D/boot/bootlogo.bmp"; if [ "$(id -u)" != 0 ]; then ! run || fail "a failed write is not reported"; [ -e "$D/lib/note" ] || fail "no second try after a failed write"; fi
echo "test-bootlogo: all passed"
