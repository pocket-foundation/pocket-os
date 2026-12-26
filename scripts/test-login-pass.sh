#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of pocket-login-pass (each handheld's own SSH password) with the image's busybox and made-up
# files: made once, kept, set for root only, a chosen one respected, a bad one replaced, failures fail.
# Runs in the build container on macOS (needs output/target from a build).
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [ "$(uname -s)" != Linux ]; then
    CLI="$(command -v podman || command -v /opt/podman/bin/podman || command -v docker)"
    "$CLI" start pocketos-builder-ctr >/dev/null
    exec "$CLI" exec -i pocketos-builder-ctr /workspace/scripts/test-login-pass.sh
fi
W="$(mktemp -d)"; trap 'rm -rf "$W"' EXIT
T="$ROOT_DIR/output/target"; mkdir -p "$W/bin" "$W/card"
for c in mkpasswd awk sed head tr mv mkdir chmod sync rm; do printf '#!/bin/sh\nexec "%s" --library-path "%s" "%s" %s "$@"\n' "$T/lib/ld-linux-aarch64.so.1" "$T/lib:$T/usr/lib" "$T/bin/busybox" "$c" > "$W/bin/$c"; done
chmod +x "$W/bin/"*
export POCKET_FILES_ROOT="$W/card" POCKET_SHADOW="$W/shadow"
F="$W/card/.pocketos/login-password"; BAD=0
run() { PATH="$W/bin:$PATH" "$ROOT_DIR/os/board/common/rootfs-overlay/usr/libexec/pocketos/pocket-login-pass"; }
hash() { sed -n 's/^root:\([^:]*\):.*/\1/p' "$W/shadow"; }
opens() { H="$(hash)"; S="${H#\$5\$}"; [ "$(printf '%s\n' "$1" | "$W/bin/mkpasswd" -P 0 -m sha256 -S "${S%%\$*}")" = "$H" ]; }
ok() { if eval "$2"; then echo "ok    $1"; else echo "FAIL  $1"; BAD=1; fi; }
IMG="$(printf 'pocketos\n' | "$W/bin/mkpasswd" -P 0 -m sha256)"
printf 'root:%s:::::::\ndaemon:*:::::::\n' "$IMG" > "$W/shadow"
ok "the test itself: the image's password opens at first" 'opens pocketos'
run; A="$(cat "$F")"
ok "a random one is made and set" '[ ${#A} = 10 ] && opens "$A"'
ok "the image's password no longer opens" '! opens pocketos'
ok "other accounts are untouched, the file is private" '[ "$(tail -n 1 "$W/shadow")" = "daemon:*:::::::" ] && [ "$(stat -c %a "$W/shadow")" = 600 ]'
H1="$(hash)"; run; ok "the next start changes nothing" '[ "$(cat "$F")" = "$A" ] && [ "$(hash)" = "$H1" ]'
printf 'root:%s:::::::\ndaemon:*:::::::\n' "$IMG" > "$W/shadow"; run
ok "after an update (new system, same card) the same one opens" '[ "$(cat "$F")" = "$A" ] && opens "$A"'
printf 'My-own_pass.1\r\n' > "$F"; run; ok "a chosen one is used" 'opens My-own_pass.1'
Q='a$b`c;d"e/f&1:%s\n'; printf '%s\n' "$Q" > "$F"; run; ok "also with every kind of sign" '[ "$(cat "$F")" = "$Q" ] && opens "$Q" && [ "$(wc -l < "$W/shadow")" = 2 ]'
for p in '' short 'has space in it' 'olé-olé-1'; do printf '%s\n' "$p" > "$F"; run; N="$(cat "$F")"; ok "replaced: '$p'" '[ "$N" != "$p" ] && [ ${#N} = 10 ] && opens "$N"'; done
rm -r "$W/card"; mkdir "$W/card"; run; ok "another card gets another one" '[ "$(cat "$F")" != "$A" ]'
printf 'daemon:*:::::::\n' > "$W/shadow"; ok "no root account: it fails" '! run'
rm -r "$W/card"; : > "$W/card"; printf 'root:%s:::::::\n' "$IMG" > "$W/shadow"; ok "a card that can't be written: it fails" '! run 2>/dev/null'
[ "$BAD" = 0 ] && echo "ALL PASSED" || { echo FAILED; exit 1; }
