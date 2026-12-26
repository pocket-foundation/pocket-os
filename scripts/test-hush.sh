#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Headphones pulled out, bluetooth gone, a game starts: the music on this device must stop, with a pocket-musicd that
# knows HUSH and with an older one that does not. Runs the UI's client and pocket-audio-route against stand-ins.
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
cat > "$D/t.c" <<'C'
#include "music_client.h"
#include <stdio.h>
int main(int c, char **v) { char r[64] = ""; int rc = music_client_cmd(v[1], c > 2 ? NULL : r, c > 2 ? 0 : sizeof(r)); printf("%d %.2s\n", rc, r); return 0; }
C
${CC:-cc} -std=c11 -Wall -Wextra -Werror -Idaemons/pocket-musicd "$D/t.c" daemons/pocket-musicd/music_client.c -o "$D/t"
cat > "$D/fake.py" <<'P'
import os, socket, subprocess, sys, threading, time
d, new = sys.argv[1], sys.argv[2] == "new"
s = socket.socket(socket.AF_UNIX); s.bind(d + "/s"); s.listen(8); got = []
def serve():
    while True:
        c, _ = s.accept(); w = c.makefile().readline().strip(); got.append(w)
        try: c.sendall(b"OK\n" if w == "PAUSE" or (new and w == "HUSH") else b"playing=1|index=0|title=x\n")
        except OSError: pass   # the UI does not always wait for the answer
        c.close()
threading.Thread(target=serve, daemon=True).start()
os.environ["POCKET_MUSIC_SOCK"] = d + "/s"
for extra in ([], ["noreply"]):
    got.clear(); out = subprocess.run([d + "/t", "HUSH"] + extra, capture_output=True, text=True).stdout
    assert out.startswith("0"), out
    time.sleep(.1); assert got == (["HUSH"] if new else ["HUSH", "PAUSE"]), got
os.unlink(d + "/s")
P
for v in new old; do python3 "$D/fake.py" "$D" $v; echo "the UI with the $v daemon: right"; done
[ "$(POCKET_MUSIC_SOCK=$D/none "$D/t" HUSH)" = "-1 " ]; echo "no daemon: said, nothing hangs"

mkdir "$D/bin" "$D/run"; printf '#!/bin/sh\nexit 0\n' > "$D/bin/amixer"
printf '#!/bin/sh\necho "$2" >> "%s/said"\ncase "$2:$NEW" in PAUSE:*|HUSH:1) echo OK;; *) echo "playing=1|";; esac\n' "$D" > "$D/bin/musicd"; chmod +x "$D/bin/"*
R=os/board/tui-brick-pro/rootfs-overlay/usr/libexec/pocketos/pocket-audio-route
sed -e "s#/usr/bin/pocket-musicd#$D/bin/musicd#g" -e "s#/run/#$D/run/#g" -e "s#/sys/#$D/sys/#g" "$R" > "$D/route"
sed -e "s,/dev/null,,g" "$D/route" | grep -v "$D" | grep -E '(^|[^a-z])/(run|sys|dev|proc)/' >/dev/null && { echo "pocket-audio-route reaches outside the test: not run"; exit 1; }
for n in 1 0; do
  : > "$D/said"; NEW=$n PATH="$D/bin:$PATH" sh "$D/route" speaker --pause >/dev/null 2>&1 || true
  [ "$(tr '\n' ' ' < "$D/said")" = "$([ $n = 1 ] && echo 'HUSH ' || echo 'HUSH PAUSE ')" ] || { echo "pocket-audio-route: $(cat "$D/said")"; exit 1; }
done
echo "pocket-audio-route with both: right"; echo "ALL PASSED"
