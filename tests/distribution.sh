#!/usr/bin/env bash
# Test the exact archives given to users after moving the SDK away from the checkout.
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
build=$(realpath "$1")
python=$2
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
unset ROOK_HOME ROOK_REGISTRY
"$repo/tools/package.sh" "$build" "$temp/release files"
cd "$temp/release files"
sha256sum --check ./*-SHA256SUMS.txt
version=$(<"$build/castrel-version.txt")
name="castrel-$version"
sdk="$name-linux-$(uname -m)"
tar -xzf "$sdk.tar.gz"
tar -xzf "$name-source.tar.gz"
test -f "$name/CMakeLists.txt"
test -x "$name/web/build.sh"
test -x "$name/android/build.sh"
test -s "$name/deps/RookLang/registry/index.json"
cmp "$name/extensions/frame/native/castrel/frame.h" "$sdk/include/castrel/frame.h"
cmp "$name/deps/RookLang/deps/CastleVM/include/rook/plugin.h" "$sdk/include/rook/plugin.h"
test -s "$sdk/lib/cmake/RookPlugin/RookPluginConfig.cmake"
test -s "$sdk/extensions/frame/rook.json"
test -x "$sdk/bin/rook-platform-web"
test -s "$name/deps/RookLang/deps/CastleVM/src/runtime/runtime.cpp"
test -s "$name/deps/RookLang/deps/CastleVM/cmake/vendor/mbedtls-3.6.8.tar.gz"
test ! -e "$name/deps/RookLang/.git"
test ! -e "$name/deps/RookLang/deps/CastleVM/.git"
cmp "$name/deps/RookLang/LICENSE" "$sdk/share/licenses/RookLang/LICENSE"
cmp "$name/deps/RookLang/deps/CastleVM/LICENSE" "$sdk/share/licenses/CastleVM/LICENSE"
cmp "$name/deps/RookLang/cmake/licenses/nlohmann-json.txt" "$sdk/share/licenses/nlohmann-json/LICENSE"
test -s "$sdk/share/licenses/CastleVM/MbedTLS.txt"
test -s "$sdk/share/licenses/CastleVM/llhttp.txt"
cmp "$name/deps/RookLang/registry/index.json" "$sdk/share/rook/registry/index.json"
test -x "$name/tools/package.sh"
test -s "$name/LICENSE"
test -s "$name/SECURITY.md"
test -s "$name/THIRD_PARTY_NOTICES.md"
test -s "$name/.github/ISSUE_TEMPLATE/bug_report.yml"
test -s "$name/.github/ISSUE_TEMPLATE/feature_request.yml"
cmp "$name/CHANGELOG.md" "$sdk/CHANGELOG.md"
mv "$sdk" "$temp/moved sdk"
mv "$name" "$temp/source tree"

cd "$temp"
prefix="$temp/moved sdk"
cmp "$temp/source tree/LICENSE" "$prefix/LICENSE"
cmp "$temp/source tree/SECURITY.md" "$prefix/SECURITY.md"
cmp "$temp/source tree/THIRD_PARTY_NOTICES.md" "$prefix/THIRD_PARTY_NOTICES.md"
grep -q 'MIT license' "$prefix/README.md"
export PATH="$prefix/bin:$PATH"
test "$(command -v rook)" = "$prefix/bin/rook"
test "$(command -v castlevm)" = "$prefix/bin/castlevm"
test "$(rook --version)" = "$("$build/rook" --version)"
test "$(castlevm --version)" = "$("$build/castlevm" --version)"
"$python" "$prefix/tests/documentation.py" "$prefix/bin/rook"
rook build "$temp/source tree/tests/cases/particles3d.rk" -o shapes.rbc
castlevm shapes.rbc --headless --frames 8 --screenshot bytecode.png
cmake -S "$prefix/examples/host" -B host -DCMAKE_PREFIX_PATH="$prefix"
cmake --build host
host/render shapes.rbc host.png
cmp bytecode.png host.png
rook search score --offline | grep -F "scoreboard@1.0.0"
ROOK_PKG_CACHE="$temp/plugin-cache" rook check "$prefix/examples/physics" --offline --frozen
rook new sample --game
(cd sample && ROOK_PKG_CACHE="$temp/empty" rook add registry:scoreboard@1.0.0 --offline &&
    ROOK_PKG_CACHE="$temp/second" rook install --frozen --offline && rook remove scoreboard)
rook test sample
rook build sample --native
sample/out/sample --headless --frames 2 --screenshot sample.png
test -s sample.png

rook test "$prefix/examples/chess/tests/chess.rk" --limit 2000000000
export XDG_DATA_HOME="$temp/data"
for game in chess gust lentera mercusuar; do
    rook run "$prefix/examples/$game" --headless --frames 42 --screenshot "$game-source.png"
    "$prefix/games/$game/$game" --headless --frames 42 --screenshot "$game-bundle.png"
    cmp "$game-source.png" "$game-bundle.png"
done
