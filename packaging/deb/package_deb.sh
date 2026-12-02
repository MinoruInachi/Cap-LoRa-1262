#!/usr/bin/env bash
set -euo pipefail
export LC_ALL=C
umask 022

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/../.." && pwd)"
PACKAGE_NAME="${PACKAGE_NAME:-m5cardputerzero-cap-lora-1262}"
PACKAGE_SUFFIX="${PACKAGE_SUFFIX:-m5stack1}"
# Optional upstream version override (for example 1.0.4+jpinput.7 for rolling
# builds). Empty means the CMake project version. It is also shown in the app.
PACKAGE_VERSION_OVERRIDE="${PACKAGE_VERSION:-}"
DEB_ARCH="arm64"
MAINTAINER="${MAINTAINER:-m5stack <m5stack@m5stack.com>}"
PARALLEL="${PARALLEL:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)}"
BUILD_DIR="${BUILD_DIR:-${ROOT_DIR}/build/package}"
STAGE_DIR="${STAGE_DIR:-${ROOT_DIR}/build/deb-root}"
DIST_DIR="${DIST_DIR:-${ROOT_DIR}/dist}"
BIN_NAME="Cap-LoRa-1262"
# Keep package-owned files separate from APPLaunch. The launcher scans this
# fixed directory for dynamic .desktop entries, while the binary's device
# resource root is fixed to INSTALL_ROOT by CMake.
INSTALL_ROOT="/usr/share/Cap-LoRa-1262"
LAUNCHER_ROOT="/usr/share/APPLaunch"
CMAKE_BIN="${CMAKE:-cmake}"
CMAKE_BUILD_TYPE="${CMAKE_BUILD_TYPE:-Release}"
CAP_LORA_SYSROOT="${CAP_LORA_SYSROOT:-}"
CAP_LORA_FORCE_CROSS="${CAP_LORA_FORCE_CROSS:-0}"
READELF_BIN="${READELF:-readelf}"

die() {
    echo "$*" >&2
    exit 1
}

if [[ ! "${PACKAGE_NAME}" =~ ^[a-z0-9][a-z0-9+.-]*$ ]]; then
    die "Invalid Debian package name: ${PACKAGE_NAME}"
fi
if [[ ! "${PACKAGE_SUFFIX}" =~ ^[A-Za-z0-9][A-Za-z0-9.+~-]*$ ]]; then
    die "Invalid Debian package revision: ${PACKAGE_SUFFIX}"
fi
# No '-': it would split into the Debian revision; no '/': it is part of the
# output file name.
if [[ -n "${PACKAGE_VERSION_OVERRIDE}" && ! "${PACKAGE_VERSION_OVERRIDE}" =~ ^[0-9][A-Za-z0-9.+~]*$ ]]; then
    die "Invalid Debian upstream version: ${PACKAGE_VERSION_OVERRIDE}"
fi
if [[ "${MAINTAINER}" == *$'\n'* || "${MAINTAINER}" == *$'\r'* ]]; then
    die "MAINTAINER must not contain newlines"
fi

validate_output_path() {
    local path="$1"
    local label="$2"
    local allowed_root="$3"
    local resolved allowed

    [[ -n "${path}" ]] || die "${label} path must not be empty."
    resolved="$(realpath -m -- "${path}")"
    allowed="$(realpath -m -- "${allowed_root}")"
    case "${resolved}" in
        "${allowed}"|"${allowed}"/*) ;;
        *) die "${label} path must be inside ${allowed}: ${path}" ;;
    esac
}

safe_remove_tree() {
    local path="$1"
    local label="$2"
    local resolved allowed

    [[ -n "${path}" ]] || die "Refusing to remove an empty ${label} path."
    resolved="$(realpath -m -- "${path}")"
    allowed="$(realpath -m -- "${ROOT_DIR}/build")"
    case "${resolved}" in
        "${allowed}"/*) ;;
        *) die "Refusing to remove ${label} outside ${allowed}: ${path}" ;;
    esac
    rm -rf -- "${path}"
}

require_command() {
    if ! command -v "$1" >/dev/null 2>&1; then
        echo "Required command not found: $1" >&2
        exit 1
    fi
}

read_cmake_cache_value() {
    local name="$1"
    local cache_file="${BUILD_DIR}/CMakeCache.txt"
    local line=""

    if [[ ! -f "${cache_file}" ]]; then
        echo "CMake cache not found: ${cache_file}" >&2
        return 1
    fi
    line="$(grep -E "^${name}(:[^=]*)?=" "${cache_file}" | tail -n 1 || true)"
    if [[ -z "${line}" ]]; then
        echo "CMake cache value not found: ${name}" >&2
        return 1
    fi
    printf "%s\n" "${line#*=}"
}

require_command realpath
validate_output_path "${BUILD_DIR}" "build" "${ROOT_DIR}/build"
validate_output_path "${STAGE_DIR}" "staging" "${ROOT_DIR}/build"
validate_output_path "${DIST_DIR}" "distribution" "${ROOT_DIR}/dist"

# Packages always carry Japanese text and input: a sysroot without GLib or
# FreeType must fail the build rather than ship a package without them.
CMAKE_CONFIGURE_ARGS=(
    -S "${ROOT_DIR}"
    -B "${BUILD_DIR}"
    -DCMAKE_BUILD_TYPE="${CMAKE_BUILD_TYPE}"
    -DCAP_LORA_BIN_NAME="${BIN_NAME}"
    -DCAP_LORA_USE_SDL=OFF
    -DCAP_LORA_JAPANESE_INPUT=ON
    -DCAP_LORA_VERSION_LABEL="${PACKAGE_VERSION_OVERRIDE}"
    -DCAP_LORA_OUTPUT_DIR="${BUILD_DIR}/dist"
)

host_arch="$(uname -m)"
if [[ "${CAP_LORA_FORCE_CROSS}" == "1" || ("${host_arch}" != "aarch64" && "${host_arch}" != "arm64") ]]; then
    if [[ -z "${CAP_LORA_SYSROOT}" ]]; then
        echo "Cross-packaging Cap-LoRa-1262 requires CAP_LORA_SYSROOT with the CardputerZero BSP." >&2
        echo "Use packaging/docker/package_deb.sh, build natively on CardputerZero, or provide the target sysroot." >&2
        exit 1
    fi
    for compiler in aarch64-linux-gnu-gcc aarch64-linux-gnu-g++; do
        require_command "${compiler}"
    done
    READELF_BIN="${READELF:-aarch64-linux-gnu-readelf}"
    export PKG_CONFIG_SYSROOT_DIR="${CAP_LORA_SYSROOT}"
    export PKG_CONFIG_LIBDIR="${CAP_LORA_SYSROOT}/usr/lib/aarch64-linux-gnu/pkgconfig:${CAP_LORA_SYSROOT}/usr/lib/pkgconfig:${CAP_LORA_SYSROOT}/usr/share/pkgconfig"
    export PKG_CONFIG_PATH=""
    CMAKE_CONFIGURE_ARGS+=(-DCMAKE_TOOLCHAIN_FILE="${ROOT_DIR}/cmake/aarch64-linux-gnu.cmake")
    CMAKE_CONFIGURE_ARGS+=(-DCMAKE_SYSROOT="${CAP_LORA_SYSROOT}")
fi

for command in "${CMAKE_BIN}" "${READELF_BIN}" dpkg-deb; do
    require_command "${command}"
done

"${CMAKE_BIN}" "${CMAKE_CONFIGURE_ARGS[@]}"
if [[ "$(read_cmake_cache_value CAP_LORA_USE_SDL)" != "OFF" ]]; then
    echo "Invalid package build: CAP_LORA_USE_SDL must be OFF." >&2
    exit 1
fi
PACKAGE_VERSION="${PACKAGE_VERSION_OVERRIDE:-$(read_cmake_cache_value CMAKE_PROJECT_VERSION)}"
if [[ -z "${PACKAGE_VERSION}" || "${PACKAGE_VERSION}" == *$'\n'* || \
      "${PACKAGE_VERSION}" == *$'\r'* || "${PACKAGE_VERSION}" == */* ]]; then
    die "Invalid Debian package version: ${PACKAGE_VERSION}"
fi
DEBIAN_VERSION="${PACKAGE_VERSION}-${PACKAGE_SUFFIX}"
"${CMAKE_BIN}" --build "${BUILD_DIR}" -j"${PARALLEL}"

EXECUTABLE="${BUILD_DIR}/dist/${BIN_NAME}"
DESKTOP_TEMPLATE="${SCRIPT_DIR}/cap-lora-1262.desktop.in"
UDEV_RULES_FILE="${SCRIPT_DIR}/70-cap-lora-1262.rules"
ICON_FILE="${SCRIPT_DIR}/images/cap-lora-1262.png"
LICENSE_FILE="${ROOT_DIR}/LICENSE"
THIRD_PARTY_NOTICES_FILE="${ROOT_DIR}/THIRD_PARTY_NOTICES.md"
LVGL_LICENSE_FILE="${ROOT_DIR}/dependencies/lvgl/LICENCE.txt"
LODEPNG_LICENSE_FILE="${ROOT_DIR}/dependencies/lvgl/src/libs/lodepng/LICENSE.txt"
MONTSERRAT_LICENSE_FILE="${ROOT_DIR}/dependencies/lvgl/scripts/built_in_font/font_license/Montserrat/OFL.txt"
SPDLOG_LICENSE_FILE="${ROOT_DIR}/dependencies/spdlog/LICENSE"
SMOOTH_UI_LICENSE_FILE="${ROOT_DIR}/dependencies/smooth_ui_toolkit/LICENSE"
RADIOLIB_LICENSE_FILE="${ROOT_DIR}/dependencies/RadioLib/license.txt"
PIGWEED_LICENSE_FILE="${ROOT_DIR}/dependencies/pigweed/LICENSE"
FUCHSIA_STDCOMPAT_LICENSE_FILE="${ROOT_DIR}/dependencies/pigweed/third_party/fuchsia/repo/LICENSE"
LAUNCHER_LICENSE_FILE="${ROOT_DIR}/dependencies/launcher/LICENSE"
for path in "${EXECUTABLE}" "${DESKTOP_TEMPLATE}" "${UDEV_RULES_FILE}" "${ICON_FILE}" "${LICENSE_FILE}" \
    "${THIRD_PARTY_NOTICES_FILE}" "${LVGL_LICENSE_FILE}" "${LODEPNG_LICENSE_FILE}" \
    "${MONTSERRAT_LICENSE_FILE}" "${SPDLOG_LICENSE_FILE}" "${SMOOTH_UI_LICENSE_FILE}" \
    "${RADIOLIB_LICENSE_FILE}" "${PIGWEED_LICENSE_FILE}" "${FUCHSIA_STDCOMPAT_LICENSE_FILE}" \
    "${LAUNCHER_LICENSE_FILE}"; do
    if [[ ! -f "${path}" ]]; then
        echo "Required file not found: ${path}" >&2
        exit 1
    fi
done

machine="$(${READELF_BIN} -h "${EXECUTABLE}" | awk -F: '/Machine:/ { sub(/^[[:space:]]+/, "", $2); print $2; exit }')"
if [[ "${machine}" != "AArch64" ]]; then
    echo "Invalid package executable architecture: expected AArch64, got ${machine:-unknown}." >&2
    exit 1
fi

dynamic_section="$(${READELF_BIN} -d "${EXECUTABLE}")"
if [[ "${dynamic_section}" == *"libSDL2"* ]]; then
    echo "Invalid package executable: SDL must not be linked in a device build." >&2
    exit 1
fi

safe_remove_tree "${STAGE_DIR}" "Debian staging"
INSTALL_EXEC_PATH="${INSTALL_ROOT}/bin/${BIN_NAME}"
INSTALL_ICON_PATH="${LAUNCHER_ROOT}/share/images/cap-lora-1262.png"
mkdir -p "${STAGE_DIR}/DEBIAN" "${STAGE_DIR}/usr/lib/udev/rules.d" \
    "${STAGE_DIR}${INSTALL_ROOT}/bin" \
    "${STAGE_DIR}${LAUNCHER_ROOT}/applications" \
    "${STAGE_DIR}${LAUNCHER_ROOT}/share/images" \
    "${STAGE_DIR}/usr/share/doc/${PACKAGE_NAME}/licenses" "${DIST_DIR}"
install -m 755 "${EXECUTABLE}" "${DIST_DIR}/${BIN_NAME}"
install -m 755 "${EXECUTABLE}" "${STAGE_DIR}${INSTALL_EXEC_PATH}"
sed -e "s|@CAP_LORA_EXEC_PATH@|${INSTALL_EXEC_PATH}|g" \
    "${DESKTOP_TEMPLATE}" >"${STAGE_DIR}${LAUNCHER_ROOT}/applications/cap-lora-1262.desktop"
install -m 644 "${UDEV_RULES_FILE}" "${STAGE_DIR}/usr/lib/udev/rules.d/70-cap-lora-1262.rules"
install -m 644 "${ICON_FILE}" "${STAGE_DIR}${INSTALL_ICON_PATH}"

# Older package revisions placed the executable directly in APPLaunch and the
# icon below the standalone resource root. Dpkg does not remove ordinary files
# that disappear from a later package, so clean only those exact legacy paths.
# The APPLaunch shared icon path remains current because the launcher resolves
# relative Icon names from that directory.
cat >"${STAGE_DIR}/DEBIAN/postinst" <<EOF
#!/bin/sh
set -eu
if [ "\${1:-}" = configure ]; then
    rm -f /usr/share/Cap-LoRa-1262/bin/M5CardputerZero-Cap-LoRa-1262
    rm -f /usr/share/APPLaunch/bin/${BIN_NAME}
    rm -f /usr/share/Cap-LoRa-1262/share/images/cap-lora-1262.png
    rm -f /etc/sudoers.d/m5cardputerzero-cap-lora-1262
    if [ -e /sys/class/leds/ext_5v_out/brightness ]; then
        chgrp gpio /sys/class/leds/ext_5v_out/brightness || true
        chmod g+w /sys/class/leds/ext_5v_out/brightness || true
    fi
    udevadm control --reload-rules >/dev/null 2>&1 || true
fi
exit 0
EOF
chmod 755 "${STAGE_DIR}/DEBIAN/postinst"
cat >"${STAGE_DIR}/DEBIAN/postrm" <<'EOF'
#!/bin/sh
set -eu
if [ "${1:-}" = remove ] || [ "${1:-}" = purge ]; then
    # The node is shared with other CardputerZero applications and the BSP
    # already defines its root:gpio 0664 policy. Never revoke that policy when
    # only this application is removed.
    udevadm control --reload-rules >/dev/null 2>&1 || true
fi
exit 0
EOF
chmod 755 "${STAGE_DIR}/DEBIAN/postrm"
install -m 644 "${LICENSE_FILE}" "${STAGE_DIR}/usr/share/doc/${PACKAGE_NAME}/LICENSE"
install -m 644 "${THIRD_PARTY_NOTICES_FILE}" \
    "${STAGE_DIR}/usr/share/doc/${PACKAGE_NAME}/THIRD_PARTY_NOTICES.md"
install -m 644 "${LVGL_LICENSE_FILE}" "${STAGE_DIR}/usr/share/doc/${PACKAGE_NAME}/licenses/LVGL.txt"
install -m 644 "${LODEPNG_LICENSE_FILE}" "${STAGE_DIR}/usr/share/doc/${PACKAGE_NAME}/licenses/LodePNG.txt"
install -m 644 "${MONTSERRAT_LICENSE_FILE}" "${STAGE_DIR}/usr/share/doc/${PACKAGE_NAME}/licenses/Montserrat-OFL.txt"
install -m 644 "${SPDLOG_LICENSE_FILE}" "${STAGE_DIR}/usr/share/doc/${PACKAGE_NAME}/licenses/spdlog.txt"
install -m 644 "${SMOOTH_UI_LICENSE_FILE}" \
    "${STAGE_DIR}/usr/share/doc/${PACKAGE_NAME}/licenses/smooth_ui_toolkit.txt"
install -m 644 "${RADIOLIB_LICENSE_FILE}" "${STAGE_DIR}/usr/share/doc/${PACKAGE_NAME}/licenses/RadioLib.txt"
install -m 644 "${PIGWEED_LICENSE_FILE}" "${STAGE_DIR}/usr/share/doc/${PACKAGE_NAME}/licenses/pigweed.txt"
install -m 644 "${FUCHSIA_STDCOMPAT_LICENSE_FILE}" \
    "${STAGE_DIR}/usr/share/doc/${PACKAGE_NAME}/licenses/fuchsia-stdcompat.txt"
install -m 644 "${LAUNCHER_LICENSE_FILE}" \
    "${STAGE_DIR}/usr/share/doc/${PACKAGE_NAME}/licenses/CardputerZero-launcher.txt"

INSTALLED_SIZE="$(du -sk "${STAGE_DIR}/usr" | awk '{print $1}')"
cat >"${STAGE_DIR}/DEBIAN/control" <<EOF
Package: ${PACKAGE_NAME}
Version: ${DEBIAN_VERSION}
Section: utils
Priority: optional
Architecture: ${DEB_ARCH}
Maintainer: ${MAINTAINER}
Depends: libc6, libstdc++6, libgcc-s1, udev, libglib2.0-0t64 | libglib2.0-0, libfreetype6
Suggests: applaunch-fcitx5-ime
Installed-Size: ${INSTALLED_SIZE}
Description: Cap LoRa-1262 application for M5CardputerZero
 LoRa SX1262 text messaging and radio diagnostics for the Cap LoRa-1262 accessory.
EOF

DEB_PATH="${DIST_DIR}/${PACKAGE_NAME}_${PACKAGE_VERSION}_${PACKAGE_SUFFIX}_${DEB_ARCH}.deb"
dpkg-deb --build --root-owner-group "${STAGE_DIR}" "${DEB_PATH}"
if [[ "$(dpkg-deb -f "${DEB_PATH}" Architecture)" != "${DEB_ARCH}" ]]; then
    echo "Generated package has an invalid architecture field." >&2
    exit 1
fi
echo "Generated Debian package: ${DEB_PATH}"
