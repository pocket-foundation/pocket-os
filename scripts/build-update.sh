#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DEVICE="${DEVICE:-${BOARD:-}}"
. "${ROOT_DIR}/scripts/device-env.sh"
OUT_DIR="${OUT_DIR_TEST:-${OUT_DIR}}"   # scripts/test-update.sh
IMAGES_DIR="${IMAGES_DIR:-${OUT_DIR}/images}"
BOARD="${DEVICE}"
VERSION="${VERSION:-$(tr -d '[:space:]' < "${ROOT_DIR}/VERSION")}"
STAGE_DIR="${OUT_DIR}/update-stage"
PKG_NAME="pocketos-${BOARD}-${VERSION}.update.tar"
PKG_PATH="${IMAGES_DIR}/${PKG_NAME}"
SUMS_PATH="${IMAGES_DIR}/SHA256SUMS-${BOARD}.txt"
# Release signing (docs/ota-architecture.md §3): Ed25519 private key, never in git
# (os/secrets/ is gitignored; scripts/gen-update-key.sh makes it). Devices whose
# image carries the matching public key refuse packages that are not signed.
SIGN_KEY="${POCKETOS_UPDATE_KEY:-${ROOT_DIR}/os/secrets/update-signing.key}"
PUB_KEY="${POCKETOS_UPDATE_PUB:-${OVERLAYS[0]}/usr/share/pocketos/update-signing.pub}"

# Linux and macOS: sha256sum (coreutils) or shasum -a 256 (same output format);
# GNU tar or bsdtar (macOS: no ._ AppleDouble files or xattrs in the package).
sha256() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$@"; else shasum -a 256 "$@"; fi; }
if tar --version 2>/dev/null | grep -q bsdtar; then
    TAR_OPTS=(--uid 0 --gid 0 --uname root --gname root --no-xattrs --no-mac-metadata --no-read-sparse)   # a file with holes would be packed in a way BusyBox tar cannot read
    export COPYFILE_DISABLE=1
else
    TAR_OPTS=(--owner=0 --group=0)
fi

# An openssl that signs Ed25519 (1.1.1+ / 3.x; macOS' LibreSSL cannot): $OPENSSL,
# the PATH one, Homebrew's, or Buildroot's host build (inside the build container).
SSL=""
if [ -f "${SIGN_KEY}" ]; then
    PROBE="$(mktemp)"; printf probe > "${PROBE}"
    for c in "${OPENSSL:-}" openssl /opt/homebrew/opt/openssl@3/bin/openssl /usr/local/opt/openssl@3/bin/openssl \
             "${ROOT_DIR}/output/host/bin/openssl"; do
        [ -n "${c}" ] || continue
        # A real file: OpenSSL needs its size, a pipe fails on Linux.
        if "${c}" pkeyutl -sign -inkey "${SIGN_KEY}" -rawin -in "${PROBE}" -out /dev/null 2>/dev/null; then
            SSL="${c}"
            break
        fi
    done
    rm -f "${PROBE}"
    if [ -z "${SSL}" ]; then
        echo "[PocketOS] ERROR: ${SIGN_KEY} exists but no openssl here can sign Ed25519 (need OpenSSL 1.1.1+; set OPENSSL=...)." >&2
        exit 1
    fi
    # Devices check against the committed public key: refuse to sign with a key that does not match it.
    PUB_NOW="$("${SSL}" pkey -in "${SIGN_KEY}" -pubout 2>/dev/null)"
    if [ -f "${PUB_KEY}" ] && [ "${PUB_NOW}" != "$(cat "${PUB_KEY}")" ] && [ "${PUB_NOW}" != "$(cat "${PUB_KEY%.pub}-spare.pub" 2>/dev/null)" ]; then
        echo "[PocketOS] ERROR: ${SIGN_KEY} does not match ${PUB_KEY}: devices would refuse this package." >&2
        exit 1
    fi
fi
# sign <file>: writes <file>.sig (64-byte raw Ed25519 signature).
sign() { "${SSL}" pkeyutl -sign -inkey "${SIGN_KEY}" -rawin -in "$1" -out "$1.sig"; }

ROOTFS_IMG=""
if [ -f "${IMAGES_DIR}/rootfs.ext4" ]; then
    ROOTFS_IMG="rootfs.ext4"
elif [ -f "${IMAGES_DIR}/rootfs.squashfs" ]; then
    ROOTFS_IMG="rootfs.squashfs"
else
    echo "[PocketOS] ERROR: ${IMAGES_DIR}/rootfs.ext4 not found. Run ./scripts/build-image.sh first." >&2
    exit 1
fi

# The first start writes before S05pocket-slot has grown the image, and ext4 keeps 4096 blocks back
# even from root: in a nearly full image /boot can't be made, and the update never confirms itself.
if [ "${ROOTFS_IMG}" = rootfs.ext4 ]; then
    python3 - "${IMAGES_DIR}/${ROOTFS_IMG}" <<'PY' || exit 1
import struct, sys
f = open(sys.argv[1], "rb"); f.seek(1024); b = f.read(100)
if len(b) == 100 and struct.unpack_from("<H", b, 56)[0] == 0xEF53:
    free = struct.unpack_from("<I", b, 12)[0] * (1024 << struct.unpack_from("<I", b, 24)[0]) >> 20
    print("[PocketOS] Free in the system image: %d MB" % free)
    if free < 16: sys.exit("[PocketOS] ERROR: less than 16 MB free in the system image: raise BR2_TARGET_ROOTFS_EXT2_SIZE in os/configs/common.config.")
PY
fi

# The version the new system will report must be the package's: with two different ones a
# handheld installs, says the update "didn't start" and is offered it again, for ever.
SYS_VERSION="$(tr -d '[:space:]' 2>/dev/null < "${OUT_DIR}/target/etc/pocketos/version" || true)"
if [ -n "${SYS_VERSION}" ] && [ "${SYS_VERSION}" != "${VERSION}" ]; then
    echo "[PocketOS] ERROR: VERSION says ${VERSION}, the built system says ${SYS_VERSION} (etc/pocketos/version in the overlay): make them equal and rebuild." >&2
    exit 1
fi

rm -rf "${STAGE_DIR}"
mkdir -p "${STAGE_DIR}"

cp -f "${IMAGES_DIR}/${ROOTFS_IMG}" "${STAGE_DIR}/${ROOTFS_IMG}"
[ -f "${IMAGES_DIR}/kernel.bin" ] && cp -f "${IMAGES_DIR}/kernel.bin" "${STAGE_DIR}/kernel.bin"
[ -f "${IMAGES_DIR}/sunxi.dtb" ]  && cp -f "${IMAGES_DIR}/sunxi.dtb"  "${STAGE_DIR}/sunxi.dtb"
# Large libretro cores that live on the ROMS partition (/mnt/SD1/cores, see
# docs/libretro-cores.md) ride along so OTA-updated devices get them too.
CORES_SRC="${IMAGES_DIR}/roms-partition/cores"
if ls "${CORES_SRC}"/*.so >/dev/null 2>&1; then
    mkdir -p "${STAGE_DIR}/cores"
    cp -f "${CORES_SRC}"/*.so "${STAGE_DIR}/cores/"
fi
printf '%s\n' "${VERSION}" > "${STAGE_DIR}/VERSION"
printf '%s\n' "${BOARD}"   > "${STAGE_DIR}/board"
# Lowest boot partition level (BOOT_LEVEL in the initramfs) this system runs on: OTA
# never writes the kernel or initramfs. Raise it only when an update really needs them.
tr -dc '0-9' < "${BOARD_DIR}/min-boot" > "${STAGE_DIR}/min-boot"

(
    cd "${STAGE_DIR}"
    sha256 "${ROOTFS_IMG}" VERSION board min-boot $([ -f kernel.bin ] && echo kernel.bin) $([ -f sunxi.dtb ] && echo sunxi.dtb) \
        $([ -d cores ] && ls cores/*.so) > sha256sums
    if [ -n "${SSL}" ]; then sign sha256sums; fi
)

tar "${TAR_OPTS[@]}" -cf "${PKG_PATH}" -C "${STAGE_DIR}" .
(
    cd "${IMAGES_DIR}"
    sha256 "${PKG_NAME}" > "${SUMS_PATH}"
)
rm -f "${SUMS_PATH}.sig"
[ -z "${SSL}" ] || sign "${SUMS_PATH}"
rm -rf "${STAGE_DIR}"

echo "[PocketOS] OTA package ready: ${PKG_PATH} ($(du -h "${PKG_PATH}" | cut -f1))"
echo "[PocketOS] Checksum file    : ${SUMS_PATH}"
if [ -n "${SSL}" ]; then
    echo "[PocketOS] Signed           : ${SUMS_PATH}.sig (+ sha256sums.sig in the package)"
else
    echo "[PocketOS] WARNING: UNSIGNED: no ${SIGN_KEY} (scripts/gen-update-key.sh makes one)." >&2
    if [ -f "${PUB_KEY}" ]; then
        echo "[PocketOS] WARNING: systems with update-signing.pub refuse this package unless <card>/.pocketos/allow-unsigned-updates exists." >&2
    fi
fi
