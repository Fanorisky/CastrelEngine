#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CASTREL_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

GAME_INPUT="${1:-${CASTREL_ROOT}/examples/platformer}"
BUILD_DIR="${BUILD_DIR:-/tmp/castrel-web-build}"

if [[ -z "${EMSDK:-}" && -f "/root/.cache/castrel-toolchains/emsdk/emsdk_env.sh" ]]; then
    # shellcheck disable=SC1091
    EMSDK_QUIET=1 source "/root/.cache/castrel-toolchains/emsdk/emsdk_env.sh"
fi

if ! command -v emcmake >/dev/null 2>&1; then
    echo "Error: emcmake not found. Activate Emscripten SDK (emsdk_env.sh) first." >&2
    exit 1
fi

if [[ -z "${ROOK_BIN:-}" ]]; then
    for candidate in \
        "${CASTREL_ROOT}/build-sdl3/rook" \
        "${CASTREL_ROOT}/build/rook" \
        "/tmp/castrel-desktop-build/rook" \
        "$(command -v rook 2>/dev/null || true)"; do
        if [[ -n "${candidate}" && -x "${candidate}" ]]; then
            ROOK_BIN="${candidate}"
            break
        fi
    done
fi

if [[ -z "${ROOK_BIN:-}" || ! -x "${ROOK_BIN}" ]]; then
    echo "Error: rook compiler not found. Build CastrelEngine desktop first or set ROOK_BIN." >&2
    exit 1
fi

if [[ -z "${CASTLEVM_DIR:-}" ]]; then
    if [[ -f "${CASTREL_ROOT}/../CastleVM/CMakeLists.txt" ]]; then
        CASTLEVM_DIR="$(cd "${CASTREL_ROOT}/../CastleVM" && pwd)"
    fi
fi

if [[ -z "${CASTLEVM_DIR:-}" || ! -f "${CASTLEVM_DIR}/CMakeLists.txt" ]]; then
    echo "Error: CastleVM source not found. Set CASTLEVM_DIR=/path/to/CastleVM." >&2
    exit 1
fi

if [[ "${GAME_INPUT}" != /* ]]; then
    GAME_INPUT="${CASTREL_ROOT}/${GAME_INPUT}"
fi

mkdir -p "${BUILD_DIR}"
GAME_RBC="${BUILD_DIR}/game.rbc"

echo "==> Compiling Rook game bytecode: ${GAME_INPUT} -> ${GAME_RBC}"
"${ROOK_BIN}" build "${GAME_INPUT}" -o "${GAME_RBC}"

ASSETS_DIR=""
if [[ -d "${GAME_INPUT}/assets" ]]; then
    ASSETS_DIR="${GAME_INPUT}/assets"
elif [[ -f "${GAME_INPUT}" && -d "$(dirname "${GAME_INPUT}")/assets" ]]; then
    ASSETS_DIR="$(dirname "${GAME_INPUT}")/assets"
fi

CMAKE_ARGS=(
    -S "${SCRIPT_DIR}"
    -B "${BUILD_DIR}"
    -DCMAKE_BUILD_TYPE=Release
    "-DCASTREL_CASTLEVM_SOURCE=${CASTLEVM_DIR}"
    "-DCASTREL_WEB_GAME_RBC=${GAME_RBC}"
)
if [[ -n "${ASSETS_DIR}" ]]; then
    echo "==> Preloading game assets: ${ASSETS_DIR}"
    CMAKE_ARGS+=("-DCASTREL_WEB_ASSETS_DIR=${ASSETS_DIR}")
else
    CMAKE_ARGS+=("-DCASTREL_WEB_ASSETS_DIR=")
fi

echo "==> Configuring Emscripten Web/WASM build in ${BUILD_DIR}"
emcmake cmake "${CMAKE_ARGS[@]}"

echo "==> Building Castrel Web/WASM bundle"
cmake --build "${BUILD_DIR}" --target castrel_web -j"$(nproc)"

echo "==> Web bundle ready: ${BUILD_DIR}/dist/index.html"
ls -lh "${BUILD_DIR}/dist/"
