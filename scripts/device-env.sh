# SPDX-License-Identifier: AGPL-3.0-only
# Sourced by the build scripts (bash): which handheld to build for. Needs ROOT_DIR.
#   DEVICE=<folder in devices/>     default tui-brick-pro
# Sets DEVICE_CONF, BOARD_DIR, OVERLAYS (common first: a device's file wins), OUT_DIR and reads the
# device.conf keys as DEV_<KEY>. The default device keeps output/; others get output-<device>/.
DEVICE="${DEVICE:-tui-brick-pro}"
case "${DEVICE}" in *[!a-z0-9-]*|"") echo "[PocketOS] ERROR: bad device name '${DEVICE}'" >&2; exit 1 ;; esac
DEVICE_CONF="${ROOT_DIR}/devices/${DEVICE}/device.conf"
if [ ! -f "${DEVICE_CONF}" ]; then
    echo "[PocketOS] ERROR: unknown device '${DEVICE}'. Known: $(cd "${ROOT_DIR}/devices" && echo */ | tr -d /)" >&2
    exit 1
fi
while IFS='=' read -r k v; do
    case "$k" in ''|\#*|*[!A-Z0-9_]*) continue ;; esac
    v="${v#\"}"; printf -v "DEV_$k" '%s' "${v%\"}"
done < "${DEVICE_CONF}"
if [ "${DEV_STATUS:-}" != "supported" ]; then
    echo "[PocketOS] ERROR: ${DEV_NAME:-${DEVICE}} is only planned: no kernel, drivers or boot files yet (devices/README.md)." >&2
    exit 1
fi
BOARD_DIR="${ROOT_DIR}/os/board/${DEVICE}"
OVERLAYS=("${ROOT_DIR}/os/board/common/rootfs-overlay" "${BOARD_DIR}/rootfs-overlay")
OUT_DIR="${ROOT_DIR}/output"
[ "${DEVICE}" = "tui-brick-pro" ] || OUT_DIR="${ROOT_DIR}/output-${DEVICE}"
