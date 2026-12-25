#!/usr/bin/env bash
set -euo pipefail
# mingw64 does not publish nlohmann-json, so install the headers before configuring.
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
curl --retry 3 -fsSL -o "$work/json.tar.xz" https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
echo "42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa  $work/json.tar.xz" | sha256sum -c
tar -C "$work" -xf "$work/json.tar.xz"
cmake -S "$work/json" -B "$work/json-build" -G Ninja -DJSON_BuildTests=OFF
cmake --install "$work/json-build" --prefix "$work/json-sdk"
export CMAKE_PREFIX_PATH="$work/json-sdk${CMAKE_PREFIX_PATH:+;$CMAKE_PREFIX_PATH}"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ \
  -DCASTREL_TEST_VIDEO_DRIVER=offscreen
cmake --build build -j 3
test "$(./build/rook.exe host-target)" = "x86_64-windows-gnu"
export SDL_VIDEO_DRIVER=dummy
export SDL_AUDIO_DRIVER=dummy
./build/rook.exe run examples/relay --headless --frames 820 \
  --input examples/relay/perfect.input --screenshot build/relay.png
./build/rook.exe build examples/relay -o build/relay.rbc
./build/castlevm.exe build/relay.rbc --headless --frames 820 \
  --assets examples/relay/assets --input examples/relay/perfect.input \
  --screenshot build/relay-vm.png
./build/rook.exe bundle examples/relay -o build/relay-native
./build/relay-native/relay --headless --frames 820 \
  --input examples/relay/perfect.input --screenshot build/relay-native.png

# Save files under a user folder whose name has letters outside ASCII. SDL asks
# Windows for the folder, so change the registry value and not just APPDATA.
data="$PWD/build/José 日本"
mkdir -p "$data"
shell_folders='HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders'
saved=$(cygpath -w "$work/shell_folders.reg")
MSYS2_ARG_CONV_EXCL='*' reg.exe export "$shell_folders" "$saved" /y
trap 'MSYS2_ARG_CONV_EXCL="*" reg.exe import "$saved"; rm -rf "$work"' EXIT
MSYS2_ARG_CONV_EXCL='*' reg.exe add "$shell_folders" /v AppData /t REG_EXPAND_SZ \
  /d "$(cygpath -w "$data")" /f
test "$(./build/rook.exe run tests/cases/save.rook --headless | tr -d '\r')" = ok
ls "$data/Castrel/demo"
test -s "$data/Castrel/demo/slot_1.json"
test -s "$data/Castrel/demo/preferences.json"
test "$(find "$data/Castrel/demo" -type f | wc -l)" = 2

# Run a game with every type of asset from a folder like that.
mkdir -p "$work/folders/src" "$work/folders/assets"
echo '{"name": "folders", "version": "1.0.0", "entry": "src/main.rook"}' > "$work/folders/rook.json"
cp tests/cases/folders.rook "$work/folders/src/main.rook"
cp examples/moonkeep/assets/{tiles.png,chime.wav} examples/gpu-scene/assets/cube.obj "$work/folders/assets"
cp examples/workshop/assets/DejaVuSans.ttf "$work/folders/assets/font.ttf"
cp examples/gltf-gallery/assets/cloudstep.glb "$work/folders/assets/scene.glb"
cp tests/cases/tone.ogg "$work/folders/assets/nada é.ogg"
echo '{}' > "$work/folders/assets/data.json"
./build/rook.exe bundle "$work/folders" -o "$work/bundle"
cp -r "$work/bundle" "$data/game"
bundled=$("$data/game/folders" --headless | tr -d '\r') || true
echo "$bundled"
test "$bundled" = ok
# The bundle must hold every library that Windows lacks.
alone=$(PATH="$(cygpath -u "$SYSTEMROOT")/System32" "$data/game/folders" --headless) || true
test "${alone%$'\r'}" = ok
tests/platforms.sh build/rook.exe windows

ctest --test-dir build --output-on-failure -R '^installer$'
tools/package-windows.sh build dist "${1:-}" "${2:-}"
