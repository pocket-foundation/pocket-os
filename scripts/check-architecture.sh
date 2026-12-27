#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# PocketOS enforceable architecture & build guardrail
# Checks: (1) Domain, layer and device boundaries, (2) 400-line file cap,
#         (3) Zero-warning builds, (4) No dangling doc pointers.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
FAIL=0

echo "[check 1/4] Domain, layer and device boundaries..."
while IFS= read -r file; do
    rel="${file#${ROOT}/frontend/src/domains/}"
    owner="${rel%%/*}"
    while IFS= read -r inc; do
        target_path="$(printf '%s' "$inc" | sed -E 's/.*#include[[:space:]]+"(domains\/[^"]+)".*/\1/')"
        target_dom="$(printf '%s' "$target_path" | cut -d/ -f2)"
        if [ "$target_dom" != "$owner" ] && \
           [ "$target_path" != "domains/media/media_session.h" ]; then
            echo "FAIL [boundary]: ${file#${ROOT}/} includes '${target_path}' (domain '${owner}' cannot import private internals of '${target_dom}')."
            echo "     FIX: Move shared contracts to frontend/src/core/ or use the public media seam."
            FAIL=1
        fi
    done < <(grep -E '^[[:space:]]*#include[[:space:]]+"domains/' "$file" || true)
done < <(find "${ROOT}/frontend/src/domains" -type f \( -name '*.c' -o -name '*.h' \))

# core/ is the bottom layer: it must not know the shell or any screen.
while IFS= read -r hit; do
    echo "FAIL [layer]: ${hit#${ROOT}/} (core/ cannot include shell/ or domains/)."
    FAIL=1
done < <(grep -rnE '^[[:space:]]*#include[[:space:]]+"(domains|shell)/' "${ROOT}/frontend/src/core" || true)

# platform/ is under core/: it must not know the shell or any screen either.
while IFS= read -r hit; do
    echo "FAIL [layer]: ${hit#${ROOT}/} (platform/ cannot include shell/ or domains/)."
    FAIL=1
done < <(grep -rnE '^[[:space:]]*#include[[:space:]]+"(domains|shell)/' "${ROOT}/frontend/src/platform" || true)

# Shared UI code knows no handheld (devices/README.md): hardware goes through platform/, facts are DEV_*.
while IFS= read -r hit; do
    echo "FAIL [device]: ${hit#${ROOT}/}"
    echo "     FIX: use a DEV_* value from devices/<device>/device.conf or a call in platform/platform.h."
    FAIL=1
done < <(grep -rnE '"[^"]*(/sys/class/(gpio|disp|graphics|thermal)|axp[0-9]+|/dev/(fb0|disp|i2c-|mmcblk)|xradio|HpSpeaker|TrimUI|Brick Pro|brick pro|Anbernic)' \
    "${ROOT}/frontend/src" --include='*.c' --include='*.h' | grep -vE '^[^:]*/frontend/src/platform/|:[0-9]+:[[:space:]]*(/?\*|//)' || true)

# Settings shows each emulator core's version: it must be the core this tree builds.
for mk in "${ROOT}"/os/package/libretro-*/libretro-*.mk; do
    pin=$(sed -n 's/^LIBRETRO_[A-Z0-9_]*_VERSION = //p' "$mk" | cut -c1-12)
    [ -z "$pin" ] || grep -qF "\"$pin\"}" "${ROOT}/frontend/src/domains/games/games_corever.c" || {
        echo "ERROR: $mk builds $pin, but frontend/src/domains/games/games_corever.c has another version for it"; exit 1; }
done
echo "[check 2/4] File size traversal budget (<= 400 lines)..."
while IFS= read -r file; do
    lines="$(wc -l < "$file")"
    if [ "$lines" -gt 400 ]; then
        echo "FAIL [size]: ${file#${ROOT}/} has ${lines} lines (cap: 400). Split by sub-responsibility."
        FAIL=1
    fi
done < <(find "${ROOT}/frontend/src" -type f \( -name '*.c' -o -name '*.h' \))

echo "[check 3/4] Zero-warning builds (pocket-inputd, pocket-musicd, pocket-boot, pocketos-ui)..."
# pocket-inputd (evdev/uinput) and pocket-boot (fbdev) are Linux-only; a macOS
# host builds them in the Buildroot container instead.
if [ "$(uname -s)" = "Linux" ]; then
    make -s -C "${ROOT}/daemons/pocket-inputd" CFLAGS="-O2 -Wall -Wextra -Werror -std=c11"
    make -s -C "${ROOT}/daemons/pocket-boot"   CFLAGS="-O2 -Wall -Wextra -Werror -std=c11"
else
    echo "  skip pocket-inputd, pocket-boot: Linux-only (built by Buildroot)"
fi
make -s -C "${ROOT}/daemons/pocket-musicd" CFLAGS="-O2 -Wall -Wextra -Werror -std=c11"
make -s -j"$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)" -C "${ROOT}/frontend" OBJDIR=build/obj-werror CFLAGS="-O2 -Wall -Wextra -Werror -std=c11"

echo "[check 4/4] Docs index pointer check (docs/INDEX.md)..."
if [ -f "${ROOT}/docs/INDEX.md" ]; then
    while IFS= read -r p; do
        if [ ! -e "${ROOT}/${p}" ]; then
            echo "FAIL [docs]: Dangling pointer in docs/INDEX.md -> '${p}' does not exist."
            FAIL=1
        fi
    done < <(grep -oE '`(docs|devices|frontend|daemons|os|scripts)/[^`]+`' "${ROOT}/docs/INDEX.md" | tr -d '`' || true)
fi

if [ "$FAIL" -ne 0 ]; then
    echo "ARCHITECTURE CHECK FAILED."
    exit 1
fi
echo "ALL ARCHITECTURE CHECKS PASSED."
