#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILDROOT_VERSION="${BUILDROOT_VERSION:-2024.02.9}"
BUILDROOT_DIR="${ROOT_DIR}/build/buildroot-${BUILDROOT_VERSION}"
DL_DIR="${BR2_DL_DIR:-${ROOT_DIR}/build/dl}"
CCACHE_DIR="${BR2_CCACHE_DIR:-${ROOT_DIR}/build/ccache}"
FAST="${FAST:-0}"
RECONFIGURE="${RECONFIGURE:-0}"
DEV_PKGS=""   # --dev=a,b: rebuild only these packages into output/target (scripts/push-dev.sh)
for arg in "$@"; do
    case "${arg}" in
        --fast)        FAST=1 ;;
        --dev=*)       DEV_PKGS="${arg#--dev=}" ;;
        --reconfigure) RECONFIGURE=1 ;;
        --device=*)    DEVICE="${arg#--device=}" ;;   # a folder in devices/
        *) echo "[PocketOS] Unknown argument: ${arg}" >&2; exit 1 ;;
    esac
done

. "${ROOT_DIR}/scripts/device-env.sh"
export DEVICE   # scripts/build-update.sh
IMAGES_DIR="${OUT_DIR}/images"
BOOT_PKG_REL="reference/mustardos/internal/device/${DEVICE}/package"   # vendor boot files
BOOT_PKG_DIR="${BOOT_PKG_DIR:-${ROOT_DIR}/${BOOT_PKG_REL}}"
GENIMAGE_CFG="${BOARD_DIR}/genimage.cfg"
GENIMAGE_TMP="${OUT_DIR}/genimage.tmp"
CONFIG_PARTS=("${ROOT_DIR}/os/configs/common.config" "${ROOT_DIR}/os/configs/soc-${DEV_SOC}.config" "${ROOT_DIR}/os/configs/device-${DEVICE}.config")

mkdir -p "${DL_DIR}" "${CCACHE_DIR}" "${OUT_DIR}"

IN_CONTAINER=0
[ -f "/.dockerenv" ] || [ -f "/run/.containerenv" ] && IN_CONTAINER=1

# Auto-detect container runtime (podman or docker) unless USE_DOCKER=0
CONTAINER_CLI="${CONTAINER_CLI:-}"
if [ -z "${CONTAINER_CLI}" ] && [ "${IN_CONTAINER}" = "0" ]; then
    if command -v podman >/dev/null 2>&1; then
        CONTAINER_CLI="podman"
    elif [ -x /opt/podman/bin/podman ]; then   # macOS installer, not yet on PATH
        CONTAINER_CLI="/opt/podman/bin/podman"
    elif command -v docker >/dev/null 2>&1 && docker info >/dev/null 2>&1; then
        CONTAINER_CLI="docker"
    fi
fi

if [ -z "${USE_DOCKER+x}" ]; then
    if [ "${IN_CONTAINER}" = "0" ] && [ -n "${CONTAINER_CLI}" ]; then
        USE_DOCKER=1
    else
        USE_DOCKER=0
    fi
fi

if [ "${USE_DOCKER}" = "0" ] && [ "${IN_CONTAINER}" = "0" ] && [ "$(uname -s)" != "Linux" ]; then
    echo "[PocketOS] ERROR: Buildroot needs Linux: install podman (or docker) so the build runs in a container." >&2
    exit 1
fi

if [ "${USE_DOCKER}" = "1" ]; then
    [ -z "${CONTAINER_CLI}" ] && CONTAINER_CLI="podman"
    IMAGE_NAME="pocketos-builder"
    CTR_NAME="pocketos-builder-ctr"

    if [ "${REBUILD_DOCKER:-0}" = "1" ] || ! "${CONTAINER_CLI}" image inspect "${IMAGE_NAME}" >/dev/null 2>&1; then
        echo "[PocketOS] Building container image '${IMAGE_NAME}' via ${CONTAINER_CLI} (cached)..."
        "${CONTAINER_CLI}" build -t "${IMAGE_NAME}" -f "${ROOT_DIR}/scripts/Dockerfile.build" "${ROOT_DIR}"
    fi

    if ! "${CONTAINER_CLI}" container inspect "${CTR_NAME}" >/dev/null 2>&1; then
        echo "[PocketOS] Creating persistent build container '${CTR_NAME}' via ${CONTAINER_CLI}..."
        USER_FLAGS=(-u "$(id -u):$(id -g)")
        if [ "${CONTAINER_CLI##*/}" = "podman" ]; then
            USER_FLAGS=(--userns=keep-id)
        fi
        # build/ or output/ may be symlinks to a case-sensitive volume (macOS hosts,
        # docs/handoff.md): mount each target at the same path so they resolve.
        LINK_MOUNTS=()
        for d in build output; do
            if [ -L "${ROOT_DIR}/${d}" ]; then
                t="$(cd "${ROOT_DIR}/${d}" && pwd -P)"
                LINK_MOUNTS+=(-v "${t}:${t}")
            fi
        done
        "${CONTAINER_CLI}" run -d \
            --name "${CTR_NAME}" \
            "${USER_FLAGS[@]}" \
            -v "${ROOT_DIR}:/workspace" \
            ${LINK_MOUNTS[@]+"${LINK_MOUNTS[@]}"} \
            -w /workspace \
            "${IMAGE_NAME}" \
            sleep infinity >/dev/null
    elif [ "$("${CONTAINER_CLI}" inspect -f '{{.State.Running}}' "${CTR_NAME}")" != "true" ]; then
        echo "[PocketOS] Starting existing build container '${CTR_NAME}'..."
        "${CONTAINER_CLI}" start "${CTR_NAME}" >/dev/null
    fi

    # Avoid host-vs-container glibc mismatch in kconfig helper if host ran configure earlier
    if [ -d "${OUT_DIR}/build/buildroot-config" ] && [ ! -f "${OUT_DIR}/build/.built_in_container" ]; then
        rm -rf "${OUT_DIR}/build/buildroot-config"
    fi

    ARGS=()
    [ "${FAST}" = "1" ] && ARGS+=(--fast)
    [ "${RECONFIGURE}" = "1" ] && ARGS+=(--reconfigure)
    [ -n "${DEV_PKGS}" ] && ARGS+=("--dev=${DEV_PKGS}")
    TTY_FLAGS=(-i)
    [ -t 0 ] && [ -t 1 ] && TTY_FLAGS=(-it)

    exec "${CONTAINER_CLI}" exec "${TTY_FLAGS[@]}" \
        -e USE_DOCKER=0 \
        -e BUILDROOT_VERSION="${BUILDROOT_VERSION}" \
        -e BR2_DL_DIR="/workspace/build/dl" \
        -e BR2_CCACHE_DIR="/workspace/build/ccache" \
        -e BOOT_PKG_DIR="/workspace/${BOOT_PKG_REL}" \
        -e DEVICE="${DEVICE}" \
        -e POCKETOS_RAMDISK="${POCKETOS_RAMDISK:-pocketos}" \
        "${CTR_NAME}" \
        /workspace/scripts/build-image.sh ${ARGS[@]+"${ARGS[@]}"}
fi
[ "${IN_CONTAINER}" = "1" ] && mkdir -p "${OUT_DIR}/build" && touch "${OUT_DIR}/build/.built_in_container"

echo "[PocketOS] Root: ${ROOT_DIR} (dl=${DL_DIR}, ccache=${CCACHE_DIR})"

if [ ! -d "${BUILDROOT_DIR}" ]; then
    mkdir -p "${ROOT_DIR}/build"
    TARBALL="${DL_DIR}/buildroot-${BUILDROOT_VERSION}.tar.xz"
    if [ ! -f "${TARBALL}" ]; then
        echo "[PocketOS] Downloading Buildroot ${BUILDROOT_VERSION}..."
        curl -4 -fL --connect-timeout 15 "https://buildroot.org/downloads/buildroot-${BUILDROOT_VERSION}.tar.xz" -o "${TARBALL}"
    fi
    tar -xf "${TARBALL}" -C "${ROOT_DIR}/build"
fi

export BR2_DL_DIR="${DL_DIR}"
export BR2_CCACHE_DIR="${CCACHE_DIR}"
WGET_IPV4="wget -4 --passive-ftp -nd -t 3 --connect-timeout=15 --read-timeout=30"

DEFCONFIG_FILE="${OUT_DIR}/device.defconfig"
cat "${CONFIG_PARTS[@]}" > "${DEFCONFIG_FILE}.new"
if [ "${RECONFIGURE}" = "1" ] || [ ! -f "${OUT_DIR}/.config" ] || ! cmp -s "${DEFCONFIG_FILE}.new" "${DEFCONFIG_FILE}"; then
    echo "[PocketOS] Configuring Buildroot with BR2_EXTERNAL=${ROOT_DIR}/os..."
    mv "${DEFCONFIG_FILE}.new" "${DEFCONFIG_FILE}"
    make -C "${BUILDROOT_DIR}" \
        O="${OUT_DIR}" \
        BR2_EXTERNAL="${ROOT_DIR}/os" \
        BR2_DEFCONFIG="${DEFCONFIG_FILE}" \
        defconfig || { rm -f "${DEFCONFIG_FILE}"; exit 1; }   # so the next run tries again
else
    rm -f "${DEFCONFIG_FILE}.new"
    echo "[PocketOS] Reusing existing ${OUT_DIR}/.config (pass --reconfigure to refresh)."
fi

# Every core and PocketOS package we ask for must really be in the settings: PPSSPP once was not (2026-12-26), and
# the image had it only because an older build had left it in output/target.
all_there() {
    local lost
    lost="$(grep -E '^BR2_PACKAGE_(LIBRETRO|POCKET)[A-Z0-9_]*=y' "${DEFCONFIG_FILE}" | grep -vxFf "${OUT_DIR}/.config" || true)"
    [ -z "${lost}" ] || { echo "[PocketOS] ERROR: not in ${OUT_DIR}/.config (try --reconfigure; look for \"recursive dependency\" in the log): ${lost}" >&2; exit 1; }
}
all_there

if [ -n "${DEV_PKGS}" ]; then
    # Developer push (scripts/push-dev.sh --build): only the named packages,
    # rebuilt and installed into output/target. No rootfs, SD image or OTA.
    [ -f "${OUT_DIR}/images/rootfs.ext4" ] || { echo "[PocketOS] ERROR: --dev needs one full build first" >&2; exit 1; }
    DEV_STAMP="$(mktemp)"   # files installed after this are stripped below
    DEV_TARGETS=()
    for p in ${DEV_PKGS//,/ }; do
        # pocketos-ui fast path: Buildroot spends ~12 s parsing its package tree before
        # any work, so once the package has been built normally, sync + incremental
        # make + install run directly with the same toolchain, pkg-config and flags
        # as POCKETOS_UI_BUILD_CMDS (os/package/pocketos-ui/pocketos-ui.mk).
        UI_B=$(ls -d "${OUT_DIR}"/build/pocketos-ui-* 2>/dev/null | head -n1)
        if [ "${p}" = "pocketos-ui" ] && [ -n "${UI_B}" ] && [ -f "${UI_B}/.stamp_built" ] && [ -z "${POCKETOS_DEV_SLOW:-}" ]; then
            echo "[PocketOS] pocketos-ui: direct incremental build in ${UI_B}"
            rsync -au --chmod=u=rwX,go=rX --exclude .git --exclude /build --exclude /pocketos-ui "${ROOT_DIR}/frontend/" "${UI_B}/"
            PATH="${OUT_DIR}/host/bin:${OUT_DIR}/host/sbin:${PATH}" make -C "${UI_B}" -j"$(nproc)" \
                CC="${OUT_DIR}/host/bin/aarch64-buildroot-linux-gnu-gcc" \
                PKG_CONFIG="${OUT_DIR}/host/bin/pkg-config" \
                MUSICD_DIR="${ROOT_DIR}/os/../daemons/pocket-musicd" \
                DEVICE="${DEVICE}" DEVICES_DIR="${ROOT_DIR}/devices"
            install -D -m 0755 "${UI_B}/pocketos-ui" "${OUT_DIR}/target/usr/bin/pocketos-ui"
            mkdir -p "${OUT_DIR}/target/usr/share/pocketos/fonts" "${OUT_DIR}/target/usr/share/pocketos/sounds" \
                "${OUT_DIR}/target/usr/share/pocketos/logo" "${OUT_DIR}/target/usr/share/pocketos/system-icons" "${OUT_DIR}/target/usr/share/pocketos/app-icons" "${OUT_DIR}/target/usr/share/pocketos/bezels" "${OUT_DIR}/target/usr/share/pocketos/controls" \
                "${OUT_DIR}/target/usr/share/pocketos/wallpapers"
            install -m 0644 "${UI_B}"/assets/fonts/*.ttf "${OUT_DIR}/target/usr/share/pocketos/fonts/"
            install -m 0644 "${UI_B}"/assets/sounds/*.wav "${OUT_DIR}/target/usr/share/pocketos/sounds/"
            install -m 0644 "${UI_B}"/assets/logo/*.png "${OUT_DIR}/target/usr/share/pocketos/logo/"
            install -m 0644 "${UI_B}"/assets/system-icons/*.png "${OUT_DIR}/target/usr/share/pocketos/system-icons/"
            install -m 0644 "${UI_B}"/assets/wallpapers/*.png "${OUT_DIR}/target/usr/share/pocketos/wallpapers/"
            install -m 0644 "${UI_B}"/assets/app-icons/*.png "${OUT_DIR}/target/usr/share/pocketos/app-icons/"
            install -m 0644 "${UI_B}"/assets/controls/*.png "${OUT_DIR}/target/usr/share/pocketos/controls/"
            install -m 0644 "${UI_B}"/assets/bezels/*.png "${UI_B}"/assets/bezels/CREDITS.md "${OUT_DIR}/target/usr/share/pocketos/bezels/"
            continue
        fi
        case "${p}" in
            pocketos-ui|pocket-webd|pocket-usbnet|pocket-scraper|pocket-netfs|libsmb2|pocket-inputd|pocket-musicd|pocket-boot|pocketos-cheats|pocketos-cedarc|pocketos-pulse-simple) DEV_TARGETS+=("${p}-rebuild") ;;
            # -rebuild does not re-apply patches: re-extract (os/patches/ffmpeg)
            ffmpeg) DEV_TARGETS+=(ffmpeg-dirclean ffmpeg) ;;
            libretro-*) DEV_TARGETS+=("${p}-dirclean" "${p}") ;;   # a game core, with os/package/<core>/*.patch
            sdl2) DEV_TARGETS+=(sdl2-dirclean sdl2) ;;   # os/patches/sdl2 (fbdev EGL "mali" driver, no ALSA hotplug thread)
            *) echo "[PocketOS] ERROR: --dev: unknown package '${p}'" >&2; exit 1 ;;
        esac
    done
    echo "[PocketOS] Dev rebuild into output/target: ${DEV_PKGS}"
    # POCKETOS_DEV_INCREMENTAL=1: the UI keeps its objects (make -MMD deps), so a one-file
    # change recompiles one file. Full and --fast image builds still start clean.
    if [ "${#DEV_TARGETS[@]}" -gt 0 ]; then
        make -C "${BUILDROOT_DIR}" O="${OUT_DIR}" WGET="${WGET_IPV4}" -j"$(nproc)" POCKETOS_DEV_INCREMENTAL=1 "${DEV_TARGETS[@]}"
    fi
    # Dev builds skip Buildroot's target-finalize, so what they installed is unstripped
    # (libavcodec: 59 MB vs 11 MB stripped; it once filled the device rootfs mid-push).
    STRIP_BIN="${OUT_DIR}/host/bin/aarch64-buildroot-linux-gnu-strip"
    if [ -x "${STRIP_BIN}" ]; then
        find "${OUT_DIR}/target/usr" -type f -newer "${DEV_STAMP}" \( -name '*.so*' -o -path '*/bin/*' -o -path '*/libexec/*' \) 2>/dev/null |
            while read -r f; do
                head -c 4 "$f" 2>/dev/null | grep -q 'ELF' && "${STRIP_BIN}" --strip-unneeded "$f" 2>/dev/null || true
            done
    fi
    rm -f "${DEV_STAMP}"
    echo "[PocketOS] Dev build done (output/target). Push with: ./scripts/push-dev.sh <ip>"
    exit 0
fi

if [ "${FAST}" = "1" ] && [ -f "${OUT_DIR}/images/rootfs.ext4" ]; then
    echo "[PocketOS] Fast incremental rebuild (pocket-inputd, pocket-musicd, pocketos-ui, pocket-webd, pocket-scraper, pocket-netfs, rootfs)..."
    make -C "${BUILDROOT_DIR}" O="${OUT_DIR}" WGET="${WGET_IPV4}" -j"$(nproc)" \
        pocket-inputd-rebuild pocket-musicd-rebuild pocketos-ui-rebuild pocket-webd-rebuild pocket-usbnet-rebuild pocket-scraper-rebuild pocket-netfs-rebuild pocket-boot-rebuild all
else
    echo "[PocketOS] Building ARM64 rootfs, daemons, and pocketos-ui..."
    # Buildroot never looks at the sources of a package it has built once: without these a full
    # build ships the UI of the last build, not the code as it is now.
    # .stamp_rsynced, not .stamp_built: a build that was stopped half way has copied, not built.
    OURS=()
    for p in pocket-inputd pocket-musicd pocketos-ui pocket-webd pocket-usbnet pocket-scraper pocket-netfs pocket-boot pocketos-cheats pocketos-pulse-simple; do
        for b in "${OUT_DIR}/build/${p}"-[0-9a-f]*/.stamp_rsynced; do
            [ -f "${b}" ] && { OURS+=("${p}-rebuild"); break; }
        done
    done
    make -C "${BUILDROOT_DIR}" O="${OUT_DIR}" WGET="${WGET_IPV4}" -j"$(nproc)" ${OURS[@]+"${OURS[@]}"} all
fi

# What was built is the code as it is now (2026-12-28: an image had the UI of ten minutes before).
same_code() {   # same_code <source folder> <package>
    local b d
    b="$(ls -d "${OUT_DIR}/build/$2"-[0-9a-f]* 2>/dev/null | head -n1)"
    d="$(rsync -rcn --out-format=%n --exclude .git --exclude target --exclude /build --include='*/' --include='*.c' --include='*.h' --include='*.rs' \
        --include='Cargo.*' --exclude='*' "$1/" "${b:-/nowhere}/" | grep -v '/$' | head -n 5 || true)"
    [ -z "${d}" ] || { echo "[PocketOS] ERROR: $2 was built from other code than $1: ${d}" >&2; exit 1; }
}
same_code "${ROOT_DIR}/frontend" pocketos-ui
for p in pocket-inputd pocket-musicd pocket-webd pocket-usbnet pocket-scraper pocket-netfs pocket-boot; do same_code "${ROOT_DIR}/daemons/${p}" "${p}"; done

all_there   # make writes the settings again

echo "[PocketOS] Staging ${DEV_NAME} vendor boot files from: ${BOOT_PKG_DIR}"
for f in boot_package.fex kernel.bin sunxi.dtb; do
    if [ ! -f "${BOOT_PKG_DIR}/${f}" ]; then
        echo "[PocketOS] ERROR: missing vendor boot file '${BOOT_PKG_DIR}/${f}'" >&2
        exit 1
    fi
    cp -u "${BOOT_PKG_DIR}/${f}" "${IMAGES_DIR}/${f}"
done
# Initramfs packed into boot.img (p1). Default: PocketOS's own (busybox from this
# build + os/board/<device>/initramfs/rdinit: A/B slot choice with a boot-try
# counter, docs/ota-architecture.md). POCKETOS_RAMDISK=vendor packs the muOS
# ramdisk.img instead (always boots p5; fallback if ours ever misbehaves).
POCKETOS_RAMDISK="${POCKETOS_RAMDISK:-pocketos}"
case "${POCKETOS_RAMDISK}" in
    pocketos)
        python3 "${ROOT_DIR}/scripts/mk-initramfs.py" "${OUT_DIR}/target" \
            "${BOARD_DIR}/initramfs" "${IMAGES_DIR}/ramdisk.img"
        ;;
    vendor)
        [ -f "${BOOT_PKG_DIR}/ramdisk.img" ] || { echo "[PocketOS] ERROR: missing '${BOOT_PKG_DIR}/ramdisk.img'" >&2; exit 1; }
        cp -f "${BOOT_PKG_DIR}/ramdisk.img" "${IMAGES_DIR}/ramdisk.img"
        echo "[PocketOS] WARNING: vendor ramdisk: the device always boots slot A (p5)"
        ;;
    *) echo "[PocketOS] ERROR: POCKETOS_RAMDISK must be 'pocketos' or 'vendor'" >&2; exit 1 ;;
esac
cp -u "${BOARD_DIR}/boot0.img" "${IMAGES_DIR}/boot0.img"
# Always stage the logo (not `cp -u`): a stale/missing file makes the vendor
# U-Boot fall back to its "show default logo" path, which looks glitched on the
# panel. genimage only includes files present in IMAGES_DIR.
cp -f "${BOARD_DIR}/bootlogo.bmp" "${IMAGES_DIR}/bootlogo.bmp"
if [ ! -s "${IMAGES_DIR}/bootlogo.bmp" ]; then
    echo "[PocketOS] ERROR: bootlogo.bmp missing or empty; U-Boot would show its default logo" >&2
    exit 1
fi
python3 "${ROOT_DIR}/scripts/mk-sunxi-boot.py" \
    "${IMAGES_DIR}/kernel.bin" \
    "${IMAGES_DIR}/ramdisk.img" \
    "${IMAGES_DIR}/boot.img" \
    "${IMAGES_DIR}/env.img"
printf 'a\n' > "${IMAGES_DIR}/pocket-slot"

# p7 ROMS seed image: FAT32 holding output/images/roms-partition/ (large
# libretro cores in /cores, see docs/libretro-cores.md). S06pocket-growroms keeps
# /cores when it reformats p7 as exFAT on first boot. The OTA package carries
# the same cores (scripts/build-update.sh) for devices updated over the air.
ROMS_SRC="${IMAGES_DIR}/roms-partition"
ROMS_IMG="${IMAGES_DIR}/roms.vfat"
mkdir -p "${ROMS_SRC}/cores"
# Proof that the card is freshly flashed: S06pocket-growroms formats p7 only with it.
echo "flashed, not started yet" > "${ROMS_SRC}/.pocketos-seed"
ROMS_KIB=$(du -sk "${ROMS_SRC}" | cut -f1)
ROMS_MIB=$(( (ROMS_KIB * 11 / 10) / 1024 + 32 ))
[ "${ROMS_MIB}" -lt 128 ] && ROMS_MIB=128
rm -f "${ROMS_IMG}"
truncate -s "${ROMS_MIB}M" "${ROMS_IMG}"
PATH="${OUT_DIR}/host/sbin:${OUT_DIR}/host/bin:${PATH}" mkfs.vfat -F 32 -n POCKETOS "${ROMS_IMG}" >/dev/null
# Every top-level entry, dot-folders included (.pocketos/fonts: the CJK font,
# os/package/pocketos-font-cjk); `*` alone would skip them.
ROMS_ENTRIES=()
while IFS= read -r e; do ROMS_ENTRIES+=("$e"); done < <(find "${ROMS_SRC}" -mindepth 1 -maxdepth 1)
PATH="${OUT_DIR}/host/sbin:${OUT_DIR}/host/bin:${PATH}" MTOOLS_SKIP_CHECK=1 \
    mcopy -s -p -i "${ROMS_IMG}" ${ROMS_ENTRIES[@]+"${ROMS_ENTRIES[@]}"} ::/
echo "[PocketOS] ROMS seed image: ${ROMS_MIB} MiB, $(find "${ROMS_SRC}/cores" -name '*.so' | wc -l) core(s) in /cores, $(find "${ROMS_SRC}" -path '*/.pocketos/fonts/*' -name '*.otf' | wc -l) font(s) in /.pocketos/fonts"

GENIMAGE_BIN="${OUT_DIR}/host/bin/genimage"
if [ ! -x "${GENIMAGE_BIN}" ]; then
    GENIMAGE_BIN="$(command -v genimage || true)"
fi
if [ -z "${GENIMAGE_BIN}" ]; then
    echo "[PocketOS] ERROR: genimage not found in ${OUT_DIR}/host/bin or PATH" >&2
    exit 1
fi

export PATH="${OUT_DIR}/host/sbin:${OUT_DIR}/host/bin:${PATH}"
GENIMAGE_ROOT="${OUT_DIR}/genimage.root"
rm -rf "${GENIMAGE_TMP}" "${GENIMAGE_ROOT}"
mkdir -p "${GENIMAGE_TMP}" "${GENIMAGE_ROOT}"

echo "[PocketOS] Generating bootable SD image with genimage..."
"${GENIMAGE_BIN}" \
    --rootpath "${GENIMAGE_ROOT}" \
    --tmppath "${GENIMAGE_TMP}" \
    --inputpath "${IMAGES_DIR}" \
    --outputpath "${IMAGES_DIR}" \
    --config "${GENIMAGE_CFG}"

IMG_PATH="${IMAGES_DIR}/pocketos-${DEVICE}.img"
echo "[PocketOS] Ready! Bootable A/B SD image: ${IMG_PATH} ($(du -h "${IMG_PATH}" | cut -f1))"
"${ROOT_DIR}/scripts/build-update.sh"
echo "[PocketOS] Flash with: ./scripts/flash-sdcard.sh <device>  (Linux /dev/sdX, macOS /dev/diskN: run it without one to list cards)"
