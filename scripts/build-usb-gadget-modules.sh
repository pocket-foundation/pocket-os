#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Build the two kernel function modules that give the Brick Pro vendor 4.9.191
# kernel a CDC ECM USB Ethernet gadget: u_ether.ko and usb_f_ecm.ko.
#
# The vendor kernel is Allwinner's A133 4.9.191 with the target's exact config.
# Modules must be built against that source (not vanilla kernel.org 4.9.191):
# Allwinner adds a field to struct usb_function_instance, so a vanilla-built
# usb_f_ecm corrupts slab memory on load.
#
# Outputs: build/kmod/extmod-a133/{u_ether,usb_f_ecm}.ko
# Safe to rerun: the source extraction, modules_prepare and module make are
# cached under build/ and build/kmod. Needs the Buildroot cross toolchain
# (output/host/bin/aarch64-buildroot-linux-gnu-gcc), so run it inside the
# build container / Buildroot package hook.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DL_DIR="${BR2_DL_DIR:-${ROOT_DIR}/build/dl}"
KSRC="${POCKET_USB_KSRC:-${ROOT_DIR}/build/kmod/a133/linux-4.9.191-a133}"
OUT="${POCKET_USB_KMOD_OUT:-${ROOT_DIR}/build/kmod/extmod-a133}"
TARBALL="${DL_DIR}/linux/linux-4.9.191-a133.tar.xz"
URL="https://github.com/Zero-Labs-CFW/zero-kernel-source/releases/download/ship10/linux-4.9.191-a133.tar.xz"
SHA256="93710f3a1f1a54678641fe15b7898fd64bc151b63377ac698c5eced8806fa743"
CFG="${ROOT_DIR}/os/package/pocket-usbnet/a133-4.9.191.config"
CROSS="${CROSS_COMPILE:-aarch64-buildroot-linux-gnu-}"

if ! command -v "${CROSS}gcc" >/dev/null 2>&1 && [ ! -x "${CROSS}gcc" ]; then
    export PATH="${ROOT_DIR}/output/host/bin:${ROOT_DIR}/output/host/sbin:${PATH}"
fi
if ! command -v "${CROSS}gcc" >/dev/null 2>&1 && [ ! -x "${CROSS}gcc" ]; then
    echo "[usb-kmod] ERROR: cross compiler ${CROSS}gcc not found; run inside the build container" >&2
    exit 1
fi

sha_of() {
    if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | awk '{print $1}';
    else shasum -a 256 "$1" | awk '{print $1}'; fi
}

mkdir -p "${DL_DIR}/linux"
if [ ! -f "${TARBALL}" ]; then
    echo "[usb-kmod] downloading Allwinner A133 4.9.191 source..."
    curl -4 -fL --connect-timeout 15 --retry 2 "${URL}" -o "${TARBALL}.tmp"
    mv "${TARBALL}.tmp" "${TARBALL}"
fi
HAVE="$(sha_of "${TARBALL}")"
if [ "${HAVE}" != "${SHA256}" ]; then
    echo "[usb-kmod] ERROR: ${TARBALL} sha256 ${HAVE} != ${SHA256}" >&2
    exit 1
fi

if [ ! -f "${KSRC}/Makefile" ]; then
    echo "[usb-kmod] extracting ${TARBALL}..."
    mkdir -p "$(dirname "${KSRC}")"
    tar -xf "${TARBALL}" -C "$(dirname "${KSRC}")"
fi
if [ ! -f "${KSRC}/include/generated/utsrelease.h" ] || ! cmp -s "${CFG}" "${KSRC}/.config"; then
    echo "[usb-kmod] preparing kernel tree (olddefconfig + modules_prepare)..."
    cp "${CFG}" "${KSRC}/.config"
    make -s -C "${KSRC}" ARCH=arm64 CROSS_COMPILE="${CROSS}" olddefconfig
    make -s -C "${KSRC}" ARCH=arm64 CROSS_COMPILE="${CROSS}" modules_prepare
fi

mkdir -p "${OUT}"
for f in f_ecm.c u_ether.c u_ecm.h u_ether.h u_ether_configfs.h u_gether.h; do
    ln -sfn "${KSRC}/drivers/usb/gadget/function/${f}" "${OUT}/${f}"
done
cp "${ROOT_DIR}/os/package/pocket-usbnet/kmod-Makefile" "${OUT}/Makefile"

echo "[usb-kmod] building ECM modules..."
make -s -C "${KSRC}" M="${OUT}" ARCH=arm64 CROSS_COMPILE="${CROSS}" modules
test -f "${OUT}/u_ether.ko" && test -f "${OUT}/usb_f_ecm.ko"
echo "[usb-kmod] ready: ${OUT}/u_ether.ko ${OUT}/usb_f_ecm.ko"
