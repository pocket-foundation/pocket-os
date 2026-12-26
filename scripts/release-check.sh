#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# The last look before a release: someone installs this exact package on a real handheld and
# looks at the screen. Keeps the answers beside the notes; publish-update.sh --push refuses a
# package without them.
#
#   scripts/release-check.sh --package=<file>            asks, writes docs/release-checks/<device>-<version>.txt
#   scripts/release-check.sh --verify --package=<file>   exit 0 when that exact file was checked
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DIR="${POCKETOS_CHECKS:-${ROOT_DIR}/docs/release-checks}"
VERIFY=0; PKG=""
for a in "$@"; do
    case "$a" in
        --verify) VERIFY=1 ;;
        --package=*) PKG="${a#*=}" ;;
        *) sed -n '3,9p' "$0"; exit 1 ;;
    esac
done
[ -f "${PKG}" ] || { echo "release-check: no package: give --package=<file>" >&2; exit 1; }
meta() { tar -xOf "${PKG}" "./$1" 2>/dev/null | tr -d '[:space:]'; }
if command -v sha256sum >/dev/null 2>&1; then SHA="$(sha256sum "${PKG}")"; else SHA="$(shasum -a 256 "${PKG}")"; fi
SHA="${SHA%% *}"; FILE="${DIR}/$(meta board)-$(meta VERSION).txt"

ASK=(
    "Installed from Settings on a real handheld that ran the last public version"
    "It restarted by itself and the picture came up"
    "Home looks right in Console UI and in Modern UI, in every theme"
    "Brightness lowest and highest: the picture can be seen"
    "Screen off for 10 seconds, then on again: the picture is back"
    "Screen off for 3 minutes, then on again: the picture is back"
    "A game starts, plays with sound and quits back to PocketOS"
    "Restart from the power menu: the picture is back"
    "Go back to the version before, then forward again: both work"
)
if [ "${VERIFY}" = 1 ]; then
    [ -f "${FILE}" ] || { echo "release-check: nobody has checked $(basename "${PKG}") on a handheld yet: scripts/release-check.sh --package=${PKG}" >&2; exit 1; }
    grep -qx "sha256=${SHA}" "${FILE}" || { echo "release-check: ${FILE} is about another build of this version: check this one" >&2; exit 1; }
    for q in "${ASK[@]}"; do grep -qxF "yes ${q}" "${FILE}" || { echo "release-check: not checked: ${q}" >&2; exit 1; }; done
    exit 0
fi
echo "$(basename "${PKG}"). Answer y only for what you have seen on the handheld."
OUT="sha256=${SHA}"$'\n'"date=$(date +%Y-%m-%d)"
for q in "${ASK[@]}"; do
    printf '  %s? [y/n] ' "${q}"; read -r r || r=n
    case "$r" in y|Y|yes) OUT="${OUT}"$'\n'"yes ${q}" ;; *) echo; echo "release-check: stopped, nothing written. Not ready to publish." >&2; exit 1 ;; esac
done
mkdir -p "${DIR}"; printf '%s\n' "${OUT}" > "${FILE}"; echo "Written: ${FILE}"
