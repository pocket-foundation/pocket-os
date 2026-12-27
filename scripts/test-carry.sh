#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of S08pocket-carry: what the first start of a new system takes over from the slot that ran before.
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
fail() { echo "FAIL: $*"; exit 1; }
start() { POCKET_CARRY_ROOT="$D/new" POCKET_CARRY_OLD="$D/old" sh os/board/common/rootfs-overlay/etc/init.d/S08pocket-carry start; }
fresh() { rm -rf "$D/old" "$D/new"; mkdir -p "$D/old/var/lib" "$D/old/etc" "$D/new/var/lib/pocketos" "$D/new/etc"; ln -s ../var/run/dropbear "$D/new/etc/dropbear"; }

fresh; mkdir -p "$D/old/var/lib/bluetooth/AA_BB/CC_DD" "$D/old/etc/dropbear"
echo key > "$D/old/var/lib/bluetooth/AA_BB/CC_DD/info"; chmod 600 "$D/old/var/lib/bluetooth/AA_BB/CC_DD/info"; echo host > "$D/old/etc/dropbear/k"
start
[ "$(cat "$D/new/var/lib/bluetooth/AA_BB/CC_DD/info")" = key ] || fail "the paired devices were lost"
[ "$(ls -l "$D/new/var/lib/bluetooth/AA_BB/CC_DD/info" | cut -c1-10)" = "-rw-------" ] || fail "the keys can be read by everyone"
[ ! -L "$D/new/etc/dropbear" ] && [ "$(cat "$D/new/etc/dropbear/k")" = host ] || fail "the ssh identity was lost"
[ -f "$D/old/var/lib/bluetooth/AA_BB/CC_DD/info" ] || fail "the old system was changed"

rm -rf "$D/new/var/lib/bluetooth"; start   # unpaired later: it must not come back at the next start
[ ! -e "$D/new/var/lib/bluetooth" ] || fail "a removed device came back"

fresh; mkdir -p "$D/old/var/lib/bluetooth/OLD" "$D/new/var/lib/bluetooth/OWN"; start
[ -d "$D/new/var/lib/bluetooth/OWN" ] && [ ! -e "$D/new/var/lib/bluetooth/OLD" ] || fail "its own devices were replaced"

fresh; start; [ -L "$D/new/etc/dropbear" ] && [ ! -e "$D/new/var/lib/bluetooth" ] || fail "an empty old system changed something"
# A mount with options but without a type tries every file system: the kernel's exFAT driver crashes on options it does not
# know, and then the handheld can't be turned off (found on a new card, where the other slot is empty).
bad=$(grep -rnE 'mount +-o +' os/board/*/rootfs-overlay | grep -vE 'remount|size=' || true)
[ -z "$bad" ] || fail "mount without -t: $bad"
fresh; ln -s "$D/run/dropbear" "$D/key"; for i in 1 2; do POCKET_DROPBEAR_ETC="$D/key" sh os/board/common/rootfs-overlay/etc/init.d/S50dropbear keydir; echo k > "$D/key/k$i"; done
[ ! -L "$D/key" ] && [ -f "$D/key/k1" ] || fail "no folder for the ssh keys on a new card"
echo "test-carry: all passed"
