#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Tests pocket-update, S99zpocket-bootok and publish-update.sh without a handheld:
# fake slots, boot folder, card and update server in a temporary folder.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
T="$(mktemp -d)"; SRV=""
trap '[ -z "$SRV" ] || kill "$SRV" 2>/dev/null; rm -rf "$T"' EXIT
O="$ROOT_DIR/os/board/common/rootfs-overlay"; SH="${TEST_SH:-sh}"
mkdir -p "$T"/{bin,k1,k2,k3,srv,run,boot,card/updates,card/cores,hand}
command -v flock >/dev/null || { printf '#!/bin/sh\nexit 0\n' > "$T/bin/flock"; chmod +x "$T/bin/flock"; }
command -v sha256sum >/dev/null || { printf '#!/bin/sh\nexec shasum -a 256 "$@"\n' > "$T/bin/sha256sum"; chmod +x "$T/bin/sha256sum"; }
export PATH="$T/bin:$PATH"
for l in /opt/homebrew/opt/openssl@3/lib/libcrypto.3.dylib; do [ ! -f "$l" ] || export POCKET_LIBCRYPTO="$l"; done
for k in 1 2 3; do OUT_DIR="$T/k$k" PUB_OUT="$T/k$k/pub" "$ROOT_DIR/scripts/gen-update-key.sh" >/dev/null; done
cp "$T/k1/pub" "$T/key.pub"; cp "$T/k2/pub" "$T/key-spare.pub"
PORT="$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])')"
( cd "$T/srv" && exec python3 -m http.server "$PORT" --bind 127.0.0.1 ) >/dev/null 2>&1 & SRV=$!
for _ in 1 2 3 4 5 6 7 8 9 10; do curl -s "http://127.0.0.1:$PORT/" >/dev/null && break; sleep 0.2; done
export POCKET_RUN="$T/run" POCKET_DATA="$T/card" POCKET_BOOT="$T/boot" POCKET_SLOT=a POCKET_SLOT_A="$T/a" POCKET_SLOT_B="$T/b" \
    POCKET_BOARD=tui-brick-pro POCKET_VERSION=1.0.0 POCKET_BOOT_ID=x POCKET_PUBKEY="$T/key.pub" POCKET_HANDOFF="$T/hand" \
    POCKET_UPDATE_FEED="http://127.0.0.1:$PORT/f.json" POCKET_UPDATER="$T/bin/upd"
printf '#!/bin/sh\nexec %s "%s/usr/libexec/pocketos/pocket-update" "$@"\n' "$SH" "$O" > "$T/bin/upd"; chmod +x "$T/bin/upd"
printf 'slot=a\nboot=1\n' > "$T/hand/slot"

N=0; BAD=0
ok() { N=$((N + 1)); if eval "$2"; then :; else BAD=$((BAD + 1)); echo "FAIL: $1"; echo "$R" | sed 's/^/      /' | head -8; fi; }
upd() { RC=0; R="$(upd_ "$@" 2>&1)" || RC=$?; }
upd_() { "$T/bin/upd" "$@"; }
has() { case "$R" in *"$1"*) return 0 ;; esac; return 1; }
refused() { [ "$RC" = 1 ] && has "$1"; }

# pkg <file> <version> <board> <min-boot> <key dir>: a small package; core text = version
pkg() {
    d="$T/st"; rm -rf "$d"; mkdir -p "$d/cores"
    head -c 3000000 /dev/zero | tr '\0' "${2:0:1}" > "$d/rootfs.ext4"
    echo "core $2" > "$d/cores/big_libretro.so"; echo same > "$d/cores/same_libretro.so"
    echo "$2" > "$d/VERSION"; [ -z "$3" ] || echo "$3" > "$d/board"; echo "$4" > "$d/min-boot"
    ( cd "$d" && sha256sum $(ls) cores/*.so > "$T/s" 2>/dev/null || true; cd "$d"; grep -v ' cores$' "$T/s" > sha256sums
      openssl pkeyutl -sign -inkey "$5/update-signing.key" -rawin -in sha256sums -out sha256sums.sig )
    COPYFILE_DISABLE=1 tar -cf "$1" -C "$d" .
}
# feed <version> <key dir> <serial> [python that edits d]
feed() {
    f="$T/srv/pocketos-tui-brick-pro-$1.update.tar"
    python3 - "$f" "$1" "http://127.0.0.1:$PORT/${f##*/}" "$3" "$T/pl" "${4:-}" <<'PY'
import hashlib, json, sys
f, v, url, serial, out, code = sys.argv[1:]
b = open(f, "rb").read()
d = dict(format=1, device="tui-brick-pro", version=v, serial=int(serial), url=url, size=len(b),
         sha256=hashlib.sha256(b).hexdigest(), min_boot=1, notes=["first", "second"])
exec(code)
open(out, "w").write(json.dumps(d))
PY
    openssl pkeyutl -sign -inkey "$2/update-signing.key" -rawin -in "$T/pl" -out "$T/pl.sig"
    python3 -c 'import base64,json,sys; json.dump({"payload":open(sys.argv[1]).read(),"sig":base64.b64encode(open(sys.argv[2],"rb").read()).decode()},open(sys.argv[3],"w"))' "$T/pl" "$T/pl.sig" "$T/srv/f.json"
}
S="$T/srv/pocketos-tui-brick-pro"; U="$T/card/updates"
for v in 1.0.0 1.1.0 1.2.0 0.9.0; do pkg "$S-$v.update.tar" "$v" tui-brick-pro 1 "$T/k1"; done
echo "core 1.0.0" > "$T/card/cores/big_libretro.so"; echo same > "$T/card/cores/same_libretro.so"
echo system > "$T/a"; : > "$T/b"

# --- check
upd check;                                 ok "no release file" 'refused "no release for this handheld"'
echo '<html>sign in</html>' > "$T/srv/f.json"; upd check; ok "sign-in page" 'refused "unexpected"'
feed 1.1.0 "$T/k3" 10; upd check;          ok "stranger signature" 'refused "signed by PocketOS"'
feed 1.1.0 "$T/k1" 10 'd["device"]="rg40xx-h"'; upd check; ok "other device" 'refused "another device"'
feed 1.1.0 "$T/k1" 10 'd["format"]=2'; upd check; ok "newer format" 'refused "full image"'
feed 1.0.0 "$T/k1" 10
upd check;                                 ok "same version" '[ $RC = 0 ] && has state=uptodate'
feed 1.1.0 "$T/k1" 20 'd["min_boot"]=2'; upd check; ok "needs full image" 'has blocked=flash'
upd download;                              ok "blocked is not downloaded" 'refused "full image"'
feed 1.1.0 "$T/k2" 30; upd check;          ok "spare key accepted" '[ $RC = 0 ] && has state=available && has note=second'
feed 1.2.0 "$T/k1" 25; upd check;          ok "replayed old file" 'refused "old answer" && grep -q latest=1.1.0 "$U/.check"'

# --- download, withdrawal
upd download;                              ok "download" '[ $RC = 0 ] && has "ready " && [ -f "$U/pocketos-tui-brick-pro-1.1.0.update.tar" ]'
echo hand > "$U/mine.update.tar"
feed 1.0.0 "$T/k1" 40; upd check;          ok "withdrawn: own download removed" '[ ! -f "$U/pocketos-tui-brick-pro-1.1.0.update.tar" ]'
ok "withdrawn: a copied file stays" '[ -f "$U/mine.update.tar" ]'
rm "$U/mine.update.tar"
feed 1.1.0 "$T/k1" 50 'd["sha256"]="0"*64'; upd check; upd download; ok "wrong checksum" 'refused "damaged" && [ ! -f "$U/.partial" ]'
feed 1.1.0 "$T/k1" 60; upd check; head -c 100000 "$S-1.1.0.update.tar" > "$U/.partial"; echo 1.1.0 > "$U/.partial.ver"
upd download;                              ok "after a partial file" '[ $RC = 0 ]'

# --- the same package compressed: taken when offered, unpacked by what is inside, not by its name
xz -6 -c "$S-1.1.0.update.tar" > "$S-1.1.0.update.tar.xz"; P="$U/pocketos-tui-brick-pro-1.1.0.update.tar"
XZ="import os; p=f+'.xz'; b=open(p,'rb').read(); d['small']=dict(url=url+'.xz', size=len(b), sha256=hashlib.sha256(b).hexdigest())"
rm -f "$P"; feed 1.1.0 "$T/k1" 61 "$XZ"; upd check; ok "small: offered" 'has "unpacked=$(wc -c < "$S-1.1.0.update.tar" | tr -d " ")" && has "update.tar.xz" && has "size=$(wc -c < "$S-1.1.0.update.tar.xz" | tr -d " ")"'
head -c 5000 "$S-1.1.0.update.tar" > "$U/.partial"; echo 1.1.0 > "$U/.partial.ver"; echo other > "$U/.partial.sha"
upd download; ok "small: downloaded, not onto a piece of the whole one" '[ $RC = 0 ] && cmp -s "$P" "$S-1.1.0.update.tar.xz" && [ ! -e "$U/.partial.sha" ]'
rm -f "$P"; head -c 800 "$S-1.1.0.update.tar.xz" > "$U/.partial"; echo 1.1.0 > "$U/.partial.ver"; sed -n 's/^sha=//p' "$U/.check" > "$U/.partial.sha"
upd download; ok "small: goes on where it stopped" '[ $RC = 0 ] && has "progress 800 " && cmp -s "$P" "$S-1.1.0.update.tar.xz"'
rm -f "$P"
for bad in 'd["small"]="x"' 'd["small"]=dict(url="file:///x", size=5, sha256="0"*64)' 'd["small"]=dict(url=url, size=10**12, sha256="0"*64)' 'd["small"]=dict(url=url, size="5", sha256="0"*64)'; do
    feed 1.1.0 "$T/k1" 62 "$bad"; upd check; ok "small: a broken entry is left out ($bad)" '[ $RC = 0 ] && has state=available && ! has unpacked= && has "size=$(wc -c < "$S-1.1.0.update.tar" | tr -d " ")"'
done
upd download;                              ok "the whole one again" '[ $RC = 0 ] && cmp -s "$P" "$S-1.1.0.update.tar"'

# --- apply: refusals leave everything alone
try() { cp "$1" "$U/t.tar"; upd apply "$U/t.tar"; }
untouched() { [ ! -s "$T/b" ] && [ ! -f "$T/boot/pocket-slot" ] && [ "$(cat "$T/card/cores/big_libretro.so")" = "core 1.0.0" ]; }
pkg "$T/x" 1.1.0 "" 1 "$T/k1"; try "$T/x";             ok "no device name" 'refused "which device" && untouched'
pkg "$T/x" 1.1.0 rg40xx-h 1 "$T/k1"; try "$T/x";       ok "other device's package" 'refused "another device" && untouched'
pkg "$T/x" 1.1.0 tui-brick-pro 1 "$T/k3"; try "$T/x";  ok "stranger's package" 'refused "signed by PocketOS" && untouched'
pkg "$T/x" 1.1.0 tui-brick-pro 2 "$T/k1"; try "$T/x";  ok "package needs full image" 'refused "full image" && untouched'
try "$S-0.9.0.update.tar";                             ok "older package" 'refused "older than" && untouched'
head -c 900000 "$S-1.1.0.update.tar" > "$T/x"; try "$T/x"; ok "cut off package" '[ $RC = 1 ] && untouched'
xz -c "$S-0.9.0.update.tar" > "$T/x"; try "$T/x";      ok "small: older package" 'refused "older than" && untouched'
pkg "$T/y" 1.1.0 tui-brick-pro 1 "$T/k3"; xz -c "$T/y" > "$T/x"; try "$T/x"; ok "small: stranger's package" 'refused "signed by PocketOS" && untouched'
head -c 900 "$S-1.1.0.update.tar.xz" > "$T/x"; try "$T/x"; ok "small: cut off" 'refused "damaged" && untouched'
python3 -c 'import sys; b=bytearray(open(sys.argv[1],"rb").read()); b[len(b)//2]^=255; open(sys.argv[2],"wb").write(b)' "$S-1.1.0.update.tar.xz" "$T/x"; try "$T/x"; ok "small: a wrong byte inside" 'refused "damaged" && untouched'
printf '#!/bin/sh\necho "x 1 1 700 0%% /"; echo "x 1 1 2000 0%% /"\n' > "$T/bin/df"; chmod +x "$T/bin/df"; try "$S-1.1.0.update.tar.xz"; rm "$T/bin/df"; hash -r
ok "small: room is counted for what it becomes" 'refused "free space" && untouched'
rm -f "$U/t.tar"; rm -rf "$U/.unpack"

# --- apply, trial, confirm, go back
export POCKET_RESCUE=true POCKET_WATCH="$T/watch"
boot() { BR=0; POCKET_BOOTOK_FOREGROUND=1 POCKET_BOOTOK_STEP=0 POCKET_BOOTOK_LIMIT=12 $SH "$O/etc/init.d/S99zpocket-bootok" start || BR=$?; sleep 0.3; }
printf '#!/bin/sh\necho 77\n' > "$T/bin/pidof"; chmod +x "$T/bin/pidof"
core() { cat "$T/card/cores/big_libretro.so"; }
# A failure or a cut on the way: the old system stays chosen, nothing half done can be started.
P11="$U/pocketos-tui-brick-pro-1.1.0.update.tar"
stays() { [ "$(cat "$T/boot/pocket-slot" 2>/dev/null || echo a)" = a ] && [ ! -f "$T/boot/pocket-boot-try" ] && [ ! -f "$U/.pending" ]; }
startable() { [ "$(head -c 100 "$T/b" | tr -d '\0' | wc -c | tr -d ' ')" != 0 ]; }
REALDD="$(command -v dd)"
# dd that fails (or is killed with the updater) at its Nth call
fakedd() { rm -f "$T/ddn"; printf '#!/bin/sh\nn=$(cat "%s/ddn" 2>/dev/null || echo 0); n=$((n+1)); echo $n > "%s/ddn"\nif [ $n = %s ]; then %s; fi\nexec %s "$@"\n' "$T" "$T" "$1" "$2" "$REALDD" > "$T/bin/dd"; chmod +x "$T/bin/dd"; hash -r; }
head -c 3000000 /dev/zero | tr '\0' o > "$T/b"
fakedd 3 'kill -9 $PPID; exit 1'; upd apply "$P11"; rm "$T/bin/dd"; hash -r
ok "cut off before the last piece: slot can't start" '[ $RC != 0 ] && stays && ! startable'
upd switch b;                              ok "no going back to a cut-off install" 'refused "no complete system" && stays'
printf 'a=1.0.0\nb=1.1.0\n' > "$U/.slots"; upd switch b; ok "nor when the note about it was lost" 'refused "no complete system" && stays'
fakedd 2 'exit 1'; upd apply "$P11"; rm "$T/bin/dd"; hash -r
ok "write error" 'refused "writing the new system failed" && stays && ! startable'
fakedd 3 'printf X | '"$REALDD"' of="'"$T/b"'" bs=1 seek=2000000 conv=notrunc 2>/dev/null'; upd apply "$P11"; rm "$T/bin/dd"; hash -r
ok "the card kept something else" 'refused "did not keep" && stays && ! startable'
mkdir "$T/boot/pocket-slot.new"; upd apply "$P11"; rmdir "$T/boot/pocket-slot.new"
ok "switch can't be written" 'refused "boot partition" && stays'
mkdir "$T/boot/pocket-boot-try.new"; upd apply "$P11"; rmdir "$T/boot/pocket-boot-try.new"
ok "counter can't be written" 'refused "boot partition" && stays'
echo "$T/b / ext4 rw 0 0" > "$T/mounts"; export POCKET_MOUNTS="$T/mounts"; cp "$T/b" "$T/b.was"; upd apply "$P11"
ok "never writes over the running system" 'refused "in use" && stays && cmp -s "$T/b" "$T/b.was"'
echo "/dev/other / ext4 rw 0 0" > "$T/mounts"
# A folder on the card that can't be deleted (a power cut on exFAT) must not stop updates for ever.
printf '#!/bin/sh\ncase "$*" in *updates/.unpack) [ ! -f "$2/stuck" ] || exit 1 ;; esac\nexec %s "$@"\n' "$(command -v rm)" > "$T/bin/rm"; chmod +x "$T/bin/rm"; hash -r
mkdir -p "$U/.unpack"; : > "$U/.unpack/stuck"; echo junk > "$T/x"; upd apply "$T/x"; command rm "$T/bin/rm"; hash -r
ok "a stuck unpack folder is put aside" 'refused "damaged" && ls -d "$U"/.unpack.bad-* >/dev/null && [ ! -f "$U/.unpack/stuck" ]'
xz -c "$P11" > "$T/x"; mv "$T/x" "$P11"   # as downloaded compressed
upd apply "$P11"
ok "installs (compressed)" '[ $RC = 0 ] && [ "$(tr -d 1 < "$T/b" | wc -c | tr -d " ")" = 0 ] && [ "$(wc -c < "$T/b" | tr -d " ")" = 3000000 ] && [ "$(cat "$T/boot/pocket-slot")" = b ] && [ -f "$T/boot/pocket-boot-try" ] && [ -s "$T/b" ]'
ok "old cores stay until it proved itself" '[ "$(core)" = "core 1.0.0" ] && [ ! -f "$T/card/cores/.slot-b/same_libretro.so" ]'
upd apply "$S-1.2.0.update.tar";           ok "no second install during a trial" 'refused "still being checked"'
export POCKET_SLOT=b POCKET_VERSION=1.1.0
boot;                                      ok "frozen ui is not confirmed" '[ -f "$T/boot/pocket-boot-try" ] && [ "$(core)" = "core 1.0.0" ]'
echo 76 > "$T/run/ui-ready"; boot;         ok "an earlier ui cannot vouch" '[ -f "$T/boot/pocket-boot-try" ]'
printf '#!/bin/sh\n[ "$1" = pocketos-ui ] && echo 77\n' > "$T/bin/pidof"
echo 77 > "$T/run/ui-ready"; boot;         ok "no button service: not confirmed" '[ -f "$T/boot/pocket-boot-try" ]'
printf '#!/bin/sh\necho 77\n' > "$T/bin/pidof"
boot;                                      ok "healthy ui confirms, new cores in" '[ ! -f "$T/boot/pocket-boot-try" ] && [ "$(core)" = "core 1.1.0" ]'
upd settle;                                ok "settle again changes nothing" '[ "$(core)" = "core 1.1.0" ]'
upd switch a; export POCKET_SLOT=a POCKET_VERSION=1.0.0; boot
ok "go back brings the old cores" '[ "$(core)" = "core 1.0.0" ] && [ "$(cat "$T/card/cores/.slot-b/big_libretro.so")" = "core 1.1.0" ]'
upd switch b; export POCKET_SLOT=b POCKET_VERSION=1.1.0; boot
ok "and forward again" '[ "$(core)" = "core 1.1.0" ] && [ -f "$T/card/cores/same_libretro.so" ]'
upd apply "$S-1.2.0.update.tar"; rm -f "$T/boot/pocket-boot-try"; boot
ok "fallback: the running system keeps its cores" '[ "$(core)" = "core 1.1.0" ]'

# --- two early cuts after an update bring the old system back (S07pocket-rescue)
export POCKET_WATCH="$T/watch" POCKET_POWER="$T/power" POCKET_UPTIME="$T/uptime" POCKET_REBOOT="$T/bin/rebooted" POCKET_RESCUE="$O/etc/init.d/S07pocket-rescue"
printf '#!/bin/sh\necho x >> "%s/reboots"\n' "$T" > "$T/bin/rebooted"; chmod +x "$T/bin/rebooted"
mkdir -p "$T/power/bat" "$T/power/usb"; echo 80 > "$T/power/bat/capacity"; echo 0 > "$T/power/usb/online"; echo "40.0 1" > "$T/uptime"
printf '#!/bin/sh\n[ "$1" != 260 ] || set -- 20   # leave no long timers behind\nexec %s "$@"\n' "$(command -v sleep)" > "$T/bin/sleep"; chmod +x "$T/bin/sleep"; hash -r
rs() { $SH "$POCKET_RESCUE" "$@"; }
fresh() { rm -f "$T/watch" "$T/reboots" "$T/run/user-off" "$T/boot/pocket-boot-try" "$T/boot/pocket-boot-fallback" "$U/.pending"; echo b > "$T/boot/pocket-slot"; printf 'a=1.0.0\nb=1.1.0\n' > "$U/.slots"; echo system > "$T/a"; }
w() { [ "$(tr '\n' ' ' < "$T/watch" 2>/dev/null)" = "$1" ]; }
export POCKET_SLOT=b POCKET_VERSION=1.1.0; R=""
fresh; rs start; ok "rescue: no watch, nothing happens" '[ ! -f "$T/watch" ] && [ ! -f "$T/reboots" ]'
fresh; echo 0 > "$T/boot/pocket-boot-try"; boot; ok "rescue: a confirmed update starts the watch" 'w "cuts=0 offs=0 early=1 "'
rs start; ok "rescue: one early cut is only counted" 'w "cuts=1 offs=0 early=1 " && [ ! -f "$T/reboots" ]'
rs stop; rs start; ok "rescue: a clean stop by a script or the battery changes nothing" 'w "cuts=1 offs=0 early=1 "'
rs start; ok "rescue: the second cut goes back" '[ "$(cat "$T/boot/pocket-slot")" = a ] && [ -f "$T/boot/pocket-boot-try" ] && [ -f "$T/reboots" ] && [ ! -f "$T/watch" ] && grep -q to_version=1.1.0 "$U/.pending" && grep -q tries=cuts "$T/boot/pocket-boot-fallback"'
POCKET_SLOT=a boot; ok "rescue: the old system starts no watch of its own" '[ ! -f "$T/watch" ] && [ ! -f "$T/boot/pocket-boot-try" ]'
fresh; rs arm; : > "$T/run/user-off"; rs stop; rs start; ok "rescue: one power off from the menu goes on watching" 'w "cuts=0 offs=1 early=1 "'
rs stop; ok "rescue: the second one ends it" '[ ! -f "$T/watch" ]'
fresh; echo "301.0 1" > "$T/uptime"; rs arm; sleep 0.5; rs start; sleep 0.5; ok "rescue: a cut after 5 minutes does not count" 'w "cuts=0 offs=0 early=0 "'
fresh; echo "40.0 1" > "$T/uptime"; echo 8 > "$T/power/bat/capacity"; rs arm; rs start; ok "rescue: an almost empty battery does not count" 'w "cuts=0 offs=0 early=0 "'
echo 1 > "$T/power/usb/online"; rs start; ok "rescue: on the charger it does" 'w "cuts=0 offs=0 early=1 "'
fresh; printf 'cuts=1\noffs=0\nearly=1\n' > "$T/watch"; : > "$T/a"; rs start; ok "rescue: nothing to go back to: this system goes on" '[ ! -f "$T/reboots" ] && [ "$(cat "$T/boot/pocket-slot")" = b ] && [ ! -f "$T/watch" ]'
fresh; echo junk > "$T/watch"; rs start; ok "rescue: a damaged note is not a cut" '[ ! -f "$T/reboots" ] && w "cuts=0 offs=0 early=1 "'
fresh; rs arm; upd switch a; ok "rescue: going back by hand ends this watch" '[ ! -f "$T/watch" ]'
fresh; echo 100 > "$T/power/bat/capacity"; export POCKET_SLOT=a POCKET_VERSION=1.1.0; rm -f "$T/boot"/pocket-*

# --- publish-update.sh makes a file the updater accepts
pkg "$S-1.3.0.update.tar" 1.3.0 tui-brick-pro 1 "$T/k1"; mkdir -p "$T/out/images"; echo "a note" > "$T/notes"
chk() { POCKETOS_CHECKS="$T/checks" "$ROOT_DIR/scripts/release-check.sh" "$@" --package="$S-1.3.0.update.tar" 2>&1; }
RC=0; R="$(chk --verify)" || RC=$?;        ok "release: nobody looked yet" 'refused "nobody has checked"'
RC=0; R="$(yes n | chk)" || RC=$?;         ok "release: a no writes nothing" 'refused "nothing written" && [ ! -d "$T/checks" ]'
yes y 2>/dev/null | chk >/dev/null || true
RC=0; R="$(chk --verify)" || RC=$?;        ok "release: checked" '[ $RC = 0 ]'
cp "$S-1.3.0.update.tar" "$T/x"; pkg "$S-1.3.0.update.tar" 1.3.0 tui-brick-pro 1 "$T/k1"; echo >> "$S-1.3.0.update.tar"
RC=0; R="$(chk --verify)" || RC=$?;        ok "release: another build needs its own look" 'refused "another build"'
cp "$T/x" "$S-1.3.0.update.tar"
publish() { OUT_DIR_TEST="$T/out" POCKETOS_UPDATE_KEY="$T/$1/update-signing.key" POCKETOS_UPDATE_PUB="$T/key.pub" POCKETOS_LIVE_FEED="http://127.0.0.1:$PORT/$2" \
    "$ROOT_DIR/scripts/publish-update.sh" --package="${3:-$S-1.3.0.update.tar}" --notes="$T/notes" 2>&1; }
RC=0; R="$(publish k3 f.json)" || RC=$?;   ok "publish: a key handhelds don't know" 'refused "does not match"'
pkg "$T/x" 1.3.0 tui-brick-pro 1 "$T/k3"; RC=0; R="$(publish k1 f.json "$T/x")" || RC=$?; ok "publish: a package signed by a stranger" 'refused "not valid"'
NOW="$(date +%s)"; feed 1.3.0 "$T/k1" $((NOW + 999999)); RC=0; R="$(publish k1 f.json)" || RC=$?; ok "publish: published serial in the future" 'refused "future"'
feed 1.3.0 "$T/k1" $((NOW + 5000)); RC=0; R="$(publish k1 f.json)" || RC=$?; ok "publish: always newer than the published one" '[ $RC = 0 ] && has "\"serial\": $((NOW + 5001))"'
if R="$(POCKETOS_UPDATE_PUB="$T/key.pub" POCKETOS_LIVE_FEED="http://127.0.0.1:$PORT/none.json" OUT_DIR_TEST="$T/out" POCKETOS_UPDATE_KEY="$T/k1/update-signing.key" "$ROOT_DIR/scripts/publish-update.sh" --package="$S-1.3.0.update.tar" --notes="$T/notes" 2>&1)"; then
    cp "$T/out/images/tui-brick-pro.json" "$T/srv/f.json"; upd check
fi
ok "publish-update.sh output" 'has latest=1.3.0 && has "note=a note" && has unpacked= && has "1.3.0.update.tar.xz"'
ok "publish: the compressed one is the same package" 'xz -dc "$T/out/images/pocketos-tui-brick-pro-1.3.0.update.tar.xz" | cmp -s - "$S-1.3.0.update.tar"'


# --- build-update.sh: the package and the system in it carry one version
mkdir -p "$T/bo/images" "$T/bo/target/etc/pocketos"; echo x > "$T/bo/images/rootfs.ext4"; echo 9.9.8 > "$T/bo/target/etc/pocketos/version"
RC=0; R="$(OUT_DIR_TEST="$T/bo" VERSION=9.9.9 POCKETOS_UPDATE_KEY="$T/none" "$ROOT_DIR/scripts/build-update.sh" 2>&1)" || RC=$?
ok "build: two versions refused" 'refused "make them equal"'

echo "$((N - BAD)) of $N passed"; [ "$BAD" = 0 ]
