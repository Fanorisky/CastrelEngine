#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CASTREL_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

GAME_INPUT="${1:-${CASTREL_ROOT}/examples/chess}"
BUILD_DIR="${BUILD_DIR:-/tmp/castrel-web-build}"

if [[ -z "${EMSDK:-}" && -f "$HOME/.cache/castrel-toolchains/emsdk/emsdk_env.sh" ]]; then
    # shellcheck disable=SC1091
    EMSDK_QUIET=1 source "$HOME/.cache/castrel-toolchains/emsdk/emsdk_env.sh"
fi

if ! command -v emcmake >/dev/null 2>&1; then
    echo "Error: emcmake not found. Activate Emscripten SDK (emsdk_env.sh) first." >&2
    exit 1
fi

if [[ -z "${ROOK_BIN:-}" ]]; then
    for candidate in \
        "${CASTREL_ROOT}/build/rook" \
        "${CASTREL_ROOT}/build-sdl3/rook" \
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

# Without an override CMake uses the same nested pin as the desktop SDK.
CASTLEVM_DIR="${CASTLEVM_DIR:-}"
if [[ -n "$CASTLEVM_DIR" ]]; then
    CASTLEVM_DIR="$(cd "$CASTLEVM_DIR" && pwd -P)"
fi

if [[ "${GAME_INPUT}" != /* ]]; then
    GAME_INPUT="${CASTREL_ROOT}/${GAME_INPUT}"
fi

mkdir -p "${BUILD_DIR}"
BUILD_DIR="$(cd "$BUILD_DIR" && pwd -P)"
source "${CASTREL_ROOT}/tools/stage-game.sh"
# Native mode compiles the game itself to WebAssembly instead of running its bytecode.
MODE="${CASTREL_WEB_MODE:-bytecode}"
castrel_stage_game "$ROOK_BIN" "$GAME_INPUT" "$BUILD_DIR" wasm32-web-emscripten "$MODE"
GAME_RBC="" GAME_C=""
if [[ "$MODE" == native ]]; then GAME_C="${CASTREL_GAME_STAGE}/game.c"; else GAME_RBC="${CASTREL_GAME_STAGE}/game.rbc"; fi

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
    "-DCASTREL_PLUGIN_DIR=${CASTREL_GAME_STAGE}/plugins"
    "-DCASTREL_WEB_NATIVE_SOURCE=${GAME_C}"
)
echo "==> Configuring Emscripten Web/WASM build in ${BUILD_DIR}"
emcmake cmake "${CMAKE_ARGS[@]}"

echo "==> Building Castrel Web/WASM bundle"
cmake --build "${BUILD_DIR}" --target castrel_web -j"${CMAKE_BUILD_PARALLEL_LEVEL:-$(nproc)}"

node "${SCRIPT_DIR}/pack.mjs" "$GAME_RBC" "$ASSETS_DIR" "${BUILD_DIR}/dist/game.data"
node - "${BUILD_DIR}/dist" <<'JS'
const fs = require('node:fs');
const [dist] = process.argv.slice(2);
const size = (name) => [name, fs.statSync(`${dist}/${name}`).size];
const sizes = JSON.stringify(Object.fromEntries(['index.wasm', 'index.compat.wasm', 'game.data'].map(size)));
const page = fs.readFileSync(`${dist}/index.html`, 'utf8');
fs.writeFileSync(`${dist}/index.html`, page.replace('</title>', `</title>\n<script>var castrelSizes = ${sizes}</script>`));
JS

echo "==> Web bundle ready: ${BUILD_DIR}/dist/index.html"
ls -lh "${BUILD_DIR}/dist/"
