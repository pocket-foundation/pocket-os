#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Offer one device's OTA package to handhelds (docs/release-process.md): makes the
# signed release file stable/<device>.json and, with --push, publishes it.
#
#   scripts/publish-update.sh [--device=<folder in devices/>] [--notes=<file>] [--package=<file>] [--push]
#
# Beside the package goes the same one compressed with xz ("small" in the release file):
# about a third of the download, for handhelds with 1.0.3 or newer. Older ones ignore it.
#
# --package: another package than output/images' (point it at an OLDER package to
#   withdraw a bad release: devices that have not updated stop seeing the newer one).
# --notes: one line per "what's new" entry (default: docs/release-notes/<version>.txt).
# Without --push nothing leaves this computer. With it: the package goes to the GitHub
# release v<version> of $RELEASES_REPO first, is downloaded again and compared, and
# only then is stable/<device>.json replaced. Other devices' files are not touched.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
RELEASES_REPO="${RELEASES_REPO:-pocket-foundation/pocket-os}"
PUSH=0; PKG=""; NOTES=""
for a in "$@"; do
    case "$a" in
        --device=*) DEVICE="${a#*=}" ;;
        --notes=*) NOTES="${a#*=}" ;;
        --package=*) PKG="${a#*=}" ;;
        --push) PUSH=1 ;;
        *) sed -n '3,15p' "$0"; exit 1 ;;
    esac
done
. "${ROOT_DIR}/scripts/device-env.sh"
OUT_DIR="${OUT_DIR_TEST:-${OUT_DIR}}"   # scripts/test-update.sh
die() { echo "[PocketOS] ERROR: $*" >&2; exit 1; }
SIGN_KEY="${POCKETOS_UPDATE_KEY:-${ROOT_DIR}/os/secrets/update-signing.key}"
[ -f "${SIGN_KEY}" ] || die "no ${SIGN_KEY}: a release must be signed (scripts/gen-update-key.sh)"
PKG="${PKG:-$(ls -t "${OUT_DIR}/images/pocketos-${DEVICE}-"*.update.tar 2>/dev/null | head -n1)}"
[ -f "${PKG}" ] || die "no package: run scripts/build-image.sh, or give --package="

WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT
meta() { tar -xOf "${PKG}" "./$1" 2>/dev/null | tr -d '[:space:]'; }
VERSION="$(meta VERSION)"
[ "$(meta board)" = "${DEVICE}" ] || die "${PKG} is for '$(meta board)', not ${DEVICE}"
tar -tf "${PKG}" | grep -q '^\./sha256sums\.sig$' || die "${PKG} is not signed: rebuild it with scripts/build-update.sh"
NOTES="${NOTES:-${ROOT_DIR}/docs/release-notes/${VERSION}.txt}"
[ -f "${NOTES}" ] || die "no release notes: write ${NOTES} (one line per entry) or give --notes="
NAME="pocketos-${DEVICE}-${VERSION}.update.tar"
URL="https://github.com/${RELEASES_REPO}/releases/download/v${VERSION}/${NAME}"
OUT="${OUT_DIR}/images/${DEVICE}.json"
SMALL="${OUT_DIR}/images/${NAME}.xz"

SSL=""
for c in "${OPENSSL:-}" openssl /opt/homebrew/opt/openssl@3/bin/openssl /usr/local/opt/openssl@3/bin/openssl; do
    [ -n "${c}" ] || continue
    printf probe > "${WORK}/probe"
    if "${c}" pkeyutl -sign -inkey "${SIGN_KEY}" -rawin -in "${WORK}/probe" -out "${WORK}/probe.sig" 2>/dev/null; then SSL="${c}"; break; fi
done
[ -n "${SSL}" ] || die "no openssl here can sign Ed25519 (brew install openssl@3, or set OPENSSL=...)"

# Handhelds trust only the two public keys in the image: refuse to publish what they would refuse.
PUB_KEY="${POCKETOS_UPDATE_PUB:-${OVERLAYS[0]}/usr/share/pocketos/update-signing.pub}"
"${SSL}" pkey -in "${SIGN_KEY}" -pubout > "${WORK}/now.pub" 2>/dev/null
cmp -s "${WORK}/now.pub" "${PUB_KEY}" || cmp -s "${WORK}/now.pub" "${PUB_KEY%.pub}-spare.pub" ||
    die "${SIGN_KEY} does not match ${PUB_KEY}: handhelds would refuse this release"
tar -xOf "${PKG}" ./sha256sums > "${WORK}/sums"; tar -xOf "${PKG}" ./sha256sums.sig > "${WORK}/sums.sig"
SIGNED=0
for k in "${PUB_KEY}" "${PUB_KEY%.pub}-spare.pub"; do
    [ -f "$k" ] && "${SSL}" pkeyutl -verify -pubin -inkey "$k" -rawin -in "${WORK}/sums" -sigfile "${WORK}/sums.sig" >/dev/null 2>&1 && SIGNED=1
done
[ "${SIGNED}" = 1 ] || die "the signature in ${PKG} is not valid: handhelds would refuse it"

# The serial (now) only ever grows: devices ignore a release file older than one they have
# seen. One made with a wrong clock would stop every handheld from updating until that date,
# so it is compared with the published file and refused when it is more than a day off.
LIVE_URL="${POCKETOS_LIVE_FEED:-https://raw.githubusercontent.com/${RELEASES_REPO}/main/stable/${DEVICE}.json}"
LIVE=0
CODE="$(curl -sSL -m 20 -D "${WORK}/head" -o "${WORK}/live" -w '%{http_code}' "${LIVE_URL}" 2>/dev/null || true)"
case "${CODE}" in
    200) LIVE="$(python3 -c 'import json,sys; print(int(json.loads(json.load(open(sys.argv[1]))["payload"])["serial"]))' "${WORK}/live")" ||
        die "can't read the published release file (${LIVE_URL})" ;;
    404) ;;
    *) [ "${PUSH}" = 0 ] || die "can't read the published release file (${LIVE_URL}): not publishing blind"
       echo "[PocketOS] WARNING: could not compare with the published release file" >&2 ;;
esac
SERIAL="$(python3 - "${WORK}/head" "${LIVE}" <<'PY'
import email.utils, sys, time
now, live = int(time.time()), int(sys.argv[2])
try:
    dates = [l.split(":", 1)[1].strip() for l in open(sys.argv[1]) if l.lower().startswith("date:")]
    real = email.utils.parsedate_to_datetime(dates[-1]).timestamp()
except Exception:
    real = now
if abs(real - now) > 86400: sys.exit("this computer's clock is wrong")
if live > now + 86400: sys.exit("the published serial lies in the future")
print(max(now, live + 1))
PY
)" || die "no serial: check this computer's date and time"

# One that is there already is used again (its bytes must not change once published), but
# only when it unpacks to exactly this package.
command -v xz >/dev/null 2>&1 || die "needs xz (brew install xz)"
if ! { [ -f "${SMALL}" ] && xz -dc "${SMALL}" 2>/dev/null | cmp -s - "${PKG}"; }; then
    echo "[PocketOS] Compressing the package ..."
    xz -6 -T0 -c "${PKG}" > "${SMALL}.new"   # 8 MB of memory to unpack
    xz -dc "${SMALL}.new" | cmp -s - "${PKG}" || die "the compressed package does not unpack to the same one"
    mv -f "${SMALL}.new" "${SMALL}"
fi
python3 - "${PKG}" "${NOTES}" "${DEVICE}" "${VERSION}" "${URL}" "$(meta min-boot)" "${WORK}/payload" "${SERIAL}" "${SMALL}" <<'PY'
import hashlib, json, os, sys, time
pkg, notes, device, version, url, min_boot, out, serial, small = sys.argv[1:]
def sha(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()
lines = [" ".join(l.split()) for l in open(notes, encoding="utf-8")]
d = {"format": 1, "device": device, "version": version, "serial": int(serial), "url": url,
     "size": os.path.getsize(pkg), "sha256": sha(pkg), "min_boot": int(min_boot or 0),
     "small": {"url": url + ".xz", "size": os.path.getsize(small), "sha256": sha(small)},
     "notes": [l for l in lines if l and not l.startswith("#")][:24]}
open(out, "w", encoding="utf-8").write(json.dumps(d, ensure_ascii=False, indent=1))
PY
"${SSL}" pkeyutl -sign -inkey "${SIGN_KEY}" -rawin -in "${WORK}/payload" -out "${WORK}/sig"
python3 - "${WORK}/payload" "${WORK}/sig" "${OUT}" <<'PY'
import base64, json, sys
payload, sig, out = sys.argv[1:]
json.dump({"payload": open(payload, encoding="utf-8").read(), "sig": base64.b64encode(open(sig, "rb").read()).decode()},
          open(out, "w", encoding="utf-8"), ensure_ascii=False, indent=1)
PY
echo "[PocketOS] ${OUT}: ${DEVICE} -> ${VERSION}"
cat "${WORK}/payload"; echo

if [ "${PUSH}" = 0 ]; then
    echo "[PocketOS] Nothing was published. Add --push to publish it to ${RELEASES_REPO}."
    exit 0
fi

# Someone has installed exactly this file on a handheld and looked at the screen.
"${ROOT_DIR}/scripts/release-check.sh" --verify --package="${PKG}" || die "not published"

command -v gh >/dev/null 2>&1 || die "needs the GitHub command line tool (gh)"
gh release view "v${VERSION}" -R "${RELEASES_REPO}" >/dev/null 2>&1 ||
    gh release create "v${VERSION}" -R "${RELEASES_REPO}" --title "PocketOS ${VERSION}" --notes-file "${NOTES}"
put() {   # put <file> <name>
    if ! curl -fsSL "${URL%/*}/$2" -o "${WORK}/back" 2>/dev/null; then
        [ "$1" -ef "${WORK}/$2" ] || cp "$1" "${WORK}/$2"
        gh release upload "v${VERSION}" "${WORK}/$2" -R "${RELEASES_REPO}"   # never replaces: a version's package is final
        # GitHub can answer 404 for a moment after an upload (1.0.3 stopped here, 2026-12-28)
        local n=0
        until curl -fsSL "${URL%/*}/$2" -o "${WORK}/back"; do
            n=$((n + 1)); [ "$n" -lt 6 ] || die "$2 is uploaded but can't be downloaded yet: run this again. ${DEVICE} still gets the release before"
            sleep 5
        done
    fi
    cmp -s "${WORK}/back" "$1" || die "the published $2 differs from this one: use a new version number. ${DEVICE} still gets the release before"
}
put "${PKG}" "${NAME}"
put "${SMALL}" "${NAME}.xz"
P="repos/${RELEASES_REPO}/contents/stable/${DEVICE}.json"
SHA="$(gh api "${P}" --jq .sha 2>/dev/null || true)"
case "${SHA}" in *[!0-9a-f]*) SHA="" ;; esac
# Without a name GitHub signs the public commit with the account's own mail address.
N="${PUBLIC_NAME:-tonywei92}"; M="${PUBLIC_MAIL:-20355806+tonywei92@users.noreply.github.com}"
gh api -X PUT "${P}" -f message="${DEVICE} ${VERSION}" -f "author[name]=${N}" -f "author[email]=${M}" -f "committer[name]=${N}" -f "committer[email]=${M}" -f content="$(base64 < "${OUT}" | tr -d '\n')" \
    ${SHA:+-f sha="${SHA}"} >/dev/null
echo "[PocketOS] ${DEVICE} handhelds now get ${VERSION} (caches: up to about 5 minutes)."
