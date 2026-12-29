#!/bin/bash
set -e

export PSPDEV="${PSPDEV:-/usr/local/pspdev}"
export PATH="$PSPDEV/bin:$PATH"

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"

# If running under WSL with sources on a Windows drive (/mnt/c/...),
# building in native Linux storage (/tmp or ~/.cache) avoids 9P filesystem latency
# and speeds up compilation by up to 5x-10x!
if [[ "${SRC_DIR}" == /mnt/* ]] && [ -z "$BUILD_DIR" ]; then
    BUILD_DIR="/tmp/opticraft_psp_build"
else
    BUILD_DIR="${BUILD_DIR:-${SRC_DIR}/build/psp}"
fi

echo "=== OptiCraft Heritage Edition: Building for PSP ==="
echo "Source directory: ${SRC_DIR}"
echo "Build directory:  ${BUILD_DIR}"
echo "PSPDEV:           ${PSPDEV}"
PSP_BOOT_TEST="${PSP_BOOT_TEST:-OFF}"
LOG_LEVEL="${MC_LOG_LEVEL:-0}"
VERTEX_LIGHTING="${PSP_VERTEX_LIGHTING:-OFF}"
if [ "${PSP_BOOT_TEST}" = "ON" ]; then
    echo "Build mode:       PSP display/controller probe"
else
    echo "Build mode:       early game startup integration"
fi
echo "Log level:        ${LOG_LEVEL}"
echo "Vertex lighting:  ${VERTEX_LIGHTING}"

# Configure ccache if present
if command -v ccache >/dev/null 2>&1; then
    echo "=== ccache detected: configuring cache settings ==="
    export CCACHE_SLOPPINESS=include_file_mtime
    export CCACHE_COMPRESS=1
    export CCACHE_COMPRESSLEVEL=6
    export CCACHE_MAXSIZE=5G
    export CCACHE_BASEDIR="${SRC_DIR}"
    export CCACHE_NOHASHDIR=1
    ccache -s 2>/dev/null || true
fi

# Select CMake generator: prefer Ninja when available
CMAKE_GEN=()
if command -v ninja >/dev/null 2>&1; then
    echo "=== Ninja build generator detected ==="
    CMAKE_GEN=("-G" "Ninja")
fi

mkdir -p "${BUILD_DIR}"
cd "${BUILD_DIR}"

cmake "${SRC_DIR}" \
    "${CMAKE_GEN[@]}" \
    -DCMAKE_TOOLCHAIN_FILE="${SRC_DIR}/cmake/psp_toolchain.cmake" \
    -DCMAKE_BUILD_TYPE="${CMAKE_BUILD_TYPE:-Release}" \
    -DMC_LOG_LEVEL="${LOG_LEVEL}" \
    -DPLATFORM=PSP \
    -DPSP_BOOT_TEST="${PSP_BOOT_TEST}" \
    -DPSP_VERTEX_LIGHTING="${VERTEX_LIGHTING}" \
    "$@"

touch "${SRC_DIR}/src/platform/Log.cpp"
cmake --build . --parallel $(nproc)

if command -v ccache >/dev/null 2>&1; then
    echo "=== ccache statistics after build ==="
    ccache -s || true
fi

echo "=== Copying EBOOT.PBP to project root and bin/psp ==="
mkdir -p "${SRC_DIR}/bin/psp"
PBP_FILE="${BUILD_DIR}/bin/psp/EBOOT.PBP"
if [ ! -f "${PBP_FILE}" ]; then
    PBP_FILE="${BUILD_DIR}/EBOOT.PBP"
fi
if [ ! -f "${PBP_FILE}" ]; then
    echo "ERROR: PSP packaging did not produce EBOOT.PBP in ${BUILD_DIR}/bin/psp or ${BUILD_DIR}." >&2
    exit 1
fi
cp -f "${PBP_FILE}" "${SRC_DIR}/bin/psp/EBOOT.PBP"
cp -f "${PBP_FILE}" "${SRC_DIR}/EBOOT.PBP"

if [ "${LOG_LEVEL}" = "2" ]; then
    PRX_FILE="${BUILD_DIR}/OptiCraft.elf.prx"
    if [ ! -f "${PRX_FILE}" ]; then
        echo "ERROR: PSPLink PRX was not produced at ${PRX_FILE}." >&2
        exit 1
    fi
    cp -f "${PRX_FILE}" "${SRC_DIR}/bin/psp/OptiCraft.prx"
    cp -f "${PRX_FILE}" "${SRC_DIR}/OptiCraft.prx"
    echo "=== Staged PSPLink PRX at project root and bin/psp ==="
else
    rm -f "${SRC_DIR}/bin/psp/OptiCraft.prx"
    rm -f "${SRC_DIR}/OptiCraft.prx"
fi

if [ "${PSP_BOOT_TEST}" != "ON" ]; then
    ASSETS_PAK="${PSP_ASSETS_PAK:-}"
    if [ -z "${ASSETS_PAK}" ]; then
        if [ -f "${SRC_DIR}/assets.pak" ]; then
            ASSETS_PAK="${SRC_DIR}/assets.pak"
        elif [ -f "${SRC_DIR}/salida/assets.pak" ]; then
            ASSETS_PAK="${SRC_DIR}/salida/assets.pak"
        fi
    fi

    if [ -n "${ASSETS_PAK}" ] && [ -f "${ASSETS_PAK}" ]; then
        cp -f "${ASSETS_PAK}" "${SRC_DIR}/bin/psp/assets.pak"
        if [[ ! "${ASSETS_PAK}" -ef "${SRC_DIR}/assets.pak" ]]; then
            cp -f "${ASSETS_PAK}" "${SRC_DIR}/assets.pak"
        fi
        echo "=== Staged assets.pak beside the PSP executable ==="
    else
        echo "WARNING: assets.pak was not found. The full-game EBOOT will not have packed game resources."
        echo "Build it with: python3 build_assets_gui.py --cli --out ./salida --only assets.pak"
        echo "Or set PSP_ASSETS_PAK to an existing assets.pak."
    fi
fi

echo "=== Build Complete! ==="
ls -lh "${SRC_DIR}/EBOOT.PBP"
