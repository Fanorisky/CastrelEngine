#!/usr/bin/env bash
# Build the runtime that `rook build --target web` packs games with.
# Usage: tools/web-runtime.sh OUTPUT
# Needs an active Emscripten SDK. CASTREL_WEB_BUILD_DIR keeps the build tree for the next run.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
out=$(realpath -m "${1:?usage: tools/web-runtime.sh OUTPUT}")
if [[ -e "$out" ]]; then
    echo "error: $out already exists" >&2
    exit 1
fi
version=$(sed -n 's/^project(CastrelEngine VERSION \([0-9.]*\).*/\1/p' "$root/CMakeLists.txt")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
build="${CASTREL_WEB_BUILD_DIR:-$work/build}"
emcmake cmake -S "$root/web" -B "$build" -DCMAKE_BUILD_TYPE=Release \
    "-DCASTREL_CASTLEVM_SOURCE=${CASTLEVM_DIR:-}" -DCASTREL_PLUGIN_DIR=
cmake --build "$build" --target castrel_web -j"${CMAKE_BUILD_PARALLEL_LEVEL:-$(nproc)}"

stage="$work/runtime"
mkdir -p "$stage/licenses"
for item in "$build"/dist/*; do
    if [[ $(basename "$item") != game.data ]]; then cp -R "$item" "$stage/"; fi
done
# The statically linked libraries require their notices next to every game.
cp "$root/LICENSE" "$stage/licenses/Castrel.txt"
cp "$root/deps/cgltf/LICENSE" "$stage/licenses/cgltf.txt"
sed -n '/Source: https:\/\/github.com\/zserge\/jsmn/,/THE SOFTWARE\.$/s/^ \* \{0,1\}//p' \
    "$root/deps/cgltf/cgltf.h" > "$stage/licenses/jsmn.txt"
castle="${CASTLEVM_DIR:-$root/deps/RookLang/deps/CastleVM}"
cp "$castle/LICENSE" "$stage/licenses/CastleVM.txt"
for archive in "$castle"/cmake/vendor/*.tar.gz; do
    entry=$(tar -tzf "$archive" | grep -E '^([^/]+/)?LICENSE$')
    tar -xzOf "$archive" "$entry" > "$stage/licenses/$(basename "$archive" .tar.gz).txt"
done
emscripten=$(em-config EMSCRIPTEN_ROOT)
cp "$emscripten/LICENSE" "$stage/licenses/Emscripten.txt"
cp "$emscripten/system/lib/libc/musl/COPYRIGHT" "$stage/licenses/musl.txt"
cp "$emscripten/system/lib/libcxx/LICENSE.TXT" "$stage/licenses/libcxx.txt"
cp "$root/deps/RookLang/cmake/licenses/nlohmann-json.txt" "$stage/licenses/"
ports=$(em-config CACHE)/ports
for library in sdl3 libpng libjpeg freetype zlib ogg vorbis; do
    notice=$(find "$ports/$library" -maxdepth 2 -type f \
        \( -iname 'LICENSE*' -o -iname 'COPYING*' -o -name README -path '*jpeg*' \) | sort | head -1)
    if [[ -z "$notice" ]]; then
        echo "error: no license found for $library in $ports" >&2
        exit 1
    fi
    cp "$notice" "$stage/licenses/$library.txt"
done
find "$ports/freetype" -name FTL.TXT -exec cat {} + >> "$stage/licenses/freetype.txt"
printf '{"castrel": "%s"}\n' "$version" > "$stage/runtime.json"
mkdir -p "$(dirname "$out")"
cp -R "$stage" "$out"
echo "Created $out"
