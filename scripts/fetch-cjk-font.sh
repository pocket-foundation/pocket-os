#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Desktop copy of the CJK fallback face (core/font_fallback.c): downloads Noto
# Sans CJK SC Regular (SIL OFL 1.1, ~16 MB) into frontend/assets/fonts/ (git-
# ignored), checked against the Buildroot package's hash. The device reads it
# from the SD card, /mnt/SD1/.pocketos/fonts/ (never the rootfs): new images
# seed it there (os/package/pocketos-font-cjk); on an existing card copy the
# file into that folder, e.g.
#   ssh root@<ip> mkdir -p /mnt/SD1/.pocketos/fonts
#   ssh root@<ip> 'cat > /mnt/SD1/.pocketos/fonts/NotoSansCJKsc-Regular.otf' \
#       < frontend/assets/fonts/NotoSansCJKsc-Regular.otf
# Without it the desktop UI falls back to a system CJK font if one is
# installed, else CJK draws nothing.
#
#   scripts/fetch-cjk-font.sh
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MK="${ROOT}/os/package/pocketos-font-cjk/pocketos-font-cjk.mk"
HASH="${ROOT}/os/package/pocketos-font-cjk/pocketos-font-cjk.hash"
DEST="${ROOT}/frontend/assets/fonts"
NAME="NotoSansCJKsc-Regular.otf"
VER="$(awk -F' = ' '/^POCKETOS_FONT_CJK_VERSION/ { print $2 }' "${MK}")"
BASE="https://github.com/notofonts/noto-cjk/raw/${VER}"

if command -v sha256sum >/dev/null 2>&1; then SHA=(sha256sum); else SHA=(shasum -a 256); fi
sum_of() { "${SHA[@]}" "$1" | cut -d' ' -f1; }
want_of() { awk -v f="$1" '$1 == "sha256" && $3 == f { print $2 }' "${HASH}"; }

fetch() {   # url, file name
    local out="${DEST}/$2" tmp
    if [ -f "${out}" ] && [ "$(sum_of "${out}")" = "$(want_of "$3")" ]; then echo "[cjk] ${out} ok"; return; fi
    tmp="$(mktemp "${DEST}/.fetch.XXXXXX")"
    trap 'rm -f "${tmp}"' EXIT
    curl -fsSL --retry 2 -o "${tmp}" "$1"
    if [ "$(sum_of "${tmp}")" != "$(want_of "$3")" ]; then echo "[cjk] checksum mismatch: $1" >&2; exit 1; fi
    mv "${tmp}" "${out}"
    trap - EXIT
    echo "[cjk] ${out}"
}

mkdir -p "${DEST}"
fetch "${BASE}/Sans/OTF/SimplifiedChinese/${NAME}" "${NAME}" "${NAME}"
fetch "${BASE}/LICENSE" "NotoSansCJK-LICENSE.txt" "LICENSE"
