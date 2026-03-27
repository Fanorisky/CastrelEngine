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
./build/rook.exe run examples/runner --headless --frames 820 \
  --input examples/runner/perfect.input --screenshot build/runner.png
./build/rook.exe build examples/runner -o build/runner.rbc
./build/castlevm.exe build/runner.rbc --headless --frames 820 \
  --assets examples/runner/assets --input examples/runner/perfect.input \
  --screenshot build/runner-vm.png
./build/rook.exe bundle examples/runner -o build/runner-native
./build/runner-native/runner --headless --frames 820 \
  --input examples/runner/perfect.input --screenshot build/runner-native.png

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
