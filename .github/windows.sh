#!/usr/bin/env bash
set -euo pipefail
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
./build/runner-native/runner.exe --headless --frames 820 \
  --input examples/runner/perfect.input --screenshot build/runner-native.png
