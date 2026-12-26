#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Builds pocket-musicd and pocket-webd for scripts/test-companion.sh, inside Linux, in a scratch folder
# (never the repo's build output). The sources come as a tar on stdin. Prints nothing but errors.
#   build.sh <scratch folder> <repo root in here>
set -euo pipefail
W="$1"; REPO="$2"; H="$REPO/output/host"
mkdir -p "$W/src"; cd "$W/src"; tar xf - 2>/dev/null
if [ -x "$H/bin/aarch64-linux-gcc" ] && [ "$(uname -m)" = aarch64 ]; then
  CCX="$H/bin/aarch64-linux-gcc"; PKG="$H/bin/pkg-config"; export PATH="$H/bin:$PATH"
else CCX="${CC:-cc}"; PKG=pkg-config; fi
make -s -C pocket-musicd CC="$CCX" PKG_CONFIG="$PKG" CFLAGS="-O2 -Wall -Wextra -Werror -std=c11" >"$W/musicd.log" 2>&1 || { cat "$W/musicd.log"; exit 1; }
cd pocket-webd
V="$REPO/output/build/pocket-webd-0.1.0/VENDOR"
if [ -d "$V" ]; then
  mkdir -p .cargo; export HOME="$W" CARGO_HOME="$W/cargo"
  printf '[source.crates-io]\nreplace-with = "v"\n[source.v]\ndirectory = "%s"\n' "$V" > .cargo/config.toml
  set -- --offline
else set --; fi
CARGO_TARGET_DIR="$W/target" cargo build --locked "$@" >"$W/webd.log" 2>&1 || { cat "$W/webd.log"; exit 1; }
CARGO_TARGET_DIR="$W/target" cargo test --locked "$@" >"$W/unit.log" 2>&1 || { cat "$W/unit.log"; exit 1; }
