#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Make the Ed25519 release signing key pair for OTA packages
# (docs/ota-architecture.md §3).
#
#   scripts/gen-update-key.sh            write both keys (refuses to overwrite)
#   scripts/gen-update-key.sh --spare    the spare pair (update-signing-spare.*): devices accept it too,
#                                        so a lost or stolen main key can be replaced over the air
#   scripts/gen-update-key.sh --force    replace an existing pair
#
# Private key: os/secrets/update-signing.key (gitignored, mode 600). Keep a copy
# offline: losing it means devices that carry the public key only take new
# packages after a full reflash or with allow-unsigned-updates. NEVER commit it.
# Public key: os/board/common/rootfs-overlay/usr/share/pocketos/update-signing.pub
# (commit it: images built from then on refuse unsigned packages).
# OUT_DIR / PUB_OUT override the two paths (tests).
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
KEY="${OUT_DIR:-${ROOT_DIR}/os/secrets}/update-signing.key"
PUB="${PUB_OUT:-${ROOT_DIR}/os/board/common/rootfs-overlay/usr/share/pocketos/update-signing.pub}"
FORCE=0
for a in "$@"; do
    case "$a" in
        --force) FORCE=1 ;;
        --spare) KEY="${KEY%.key}-spare.key"; PUB="${PUB%.pub}-spare.pub" ;;
        *) echo "usage: $0 [--spare] [--force]" >&2; exit 1 ;;
    esac
done

if [ -f "${KEY}" ] && [ "${FORCE}" = "0" ]; then
    echo "[PocketOS] ${KEY} already exists (--force replaces it; devices with the old public key would then refuse new packages)." >&2
    exit 1
fi

# OpenSSL 1.1.1+ / 3.x (macOS' /usr/bin/openssl is LibreSSL and has no Ed25519 genpkey).
SSL=""
for c in "${OPENSSL:-}" openssl /opt/homebrew/opt/openssl@3/bin/openssl /usr/local/opt/openssl@3/bin/openssl; do
    [ -n "${c}" ] || continue
    if "${c}" genpkey -algorithm ed25519 >/dev/null 2>&1; then SSL="${c}"; break; fi
done
if [ -z "${SSL}" ]; then
    echo "[PocketOS] ERROR: need OpenSSL 1.1.1+ (macOS: brew install openssl@3, or set OPENSSL=...)." >&2
    exit 1
fi

mkdir -p "$(dirname "${KEY}")" "$(dirname "${PUB}")"
chmod 700 "$(dirname "${KEY}")"
umask 077
"${SSL}" genpkey -algorithm ed25519 -out "${KEY}.new"
mv -f "${KEY}.new" "${KEY}"
umask 022
"${SSL}" pkey -in "${KEY}" -pubout -out "${PUB}"

echo "[PocketOS] private key: ${KEY} (secret: back it up offline, never commit it)"
echo "[PocketOS] public key : ${PUB} (commit this one)"
echo "[PocketOS] scripts/build-update.sh now signs every package with it."
