#!/usr/bin/env bash
set -euo pipefail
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
./build/relay-native/relay.exe --headless --frames 820 \
  --input examples/relay/perfect.input --screenshot build/relay-native.png
