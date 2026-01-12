<p align="center">
  <img src="docs/media/castrel.svg" alt="Castrel Engine logo" width="104" height="104">
</p>

<h1 align="center">Castrel Engine</h1>

<p align="center">
  A 2D and 3D game engine for <a href="https://github.com/Fanorisky/RookLang">Rook</a>.
  Build games for <a href="https://github.com/Fanorisky/CastleVM">CastleVM</a> or compile native executables.
</p>

<p align="center">
  <a href="docs/game.md">Engine guide</a> ·
  <a href="SDK.md">Linux SDK</a> ·
  <a href="CONTRIBUTING.md">Development</a> ·
  <a href="CHANGELOG.md">Release notes</a>
</p>

<p align="center">
</p>

Castrel combines a fixed-step Rook game loop with 2D scenes, a 3D renderer, input, UI, audio, assets, and save data. Develop in Rook source or CastleVM bytecode, then make optimized native builds with the same game API. Software and OpenGL rendering support reproducible headless runs.

## Build on Linux

Use a C11 and C++20 toolchain, CMake 3.20 or newer, SDL3, libpng, libjpeg, FreeType, libsndfile, OpenGL, EGL headers, and nlohmann/json 3.9 or newer. The tests use Python 3.9 or newer and Pillow. On Debian 13 or Ubuntu 26.04, install the dependencies with this command.

```sh
sudo apt install build-essential cmake ninja-build python3 \
  libsdl3-dev libpng-dev libjpeg-dev libfreetype-dev libsndfile1-dev \
  libgl-dev libegl-dev nlohmann-json3-dev python3-pil \
  libgl1-mesa-dri xvfb xauth
```

Build the SDK and run a game.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 2
export PATH="$PWD/build:$PATH"
```

Press **Enter** to start. Use **Left** and **Right** to move, then press **Space** to jump. On a machine without a display, use the [headless replay](#run-a-headless-replay).

## Create a game

```sh
rook new demo --game
rook test demo
rook run demo --watch
```

Move the purple square with **Left** and **Right**. Change the movement speed in `demo/src/main.rook` and save. The development runner applies compatible code changes at a frame boundary. Press **Esc** to close the game.

The [starter project](templates/game.rook) includes input, rendering, and a test for the screen edges. To create a native executable with its assets, run `rook bundle demo -o dist/demo` and start `dist/demo/demo`.

Native builds default to `-O2`. Try `rook bundle demo -O3 --lto -o dist/tuned` with a matching compiler and linker. Compare frame times with the same recorded input before choosing release flags. Reserve `--cpu-native` for machines with the CPU features of the build host.

## Examples

| Project | Run from the repository root | Focus |
| --- | --- | --- |
| [GPU Scene](examples/gpu-scene.rook) | `rook run examples/gpu-scene.rook --assets examples/gpu-scene/assets` | OBJ loading, scene lighting, and instanced mesh rendering |
| [glTF fixtures](tests/gltf.py) | `ctest --test-dir build -R gltf_api` | Static glTF 2.0 and GLB import on both renderers and all language targets |

Drag with the primary mouse button to look around. **Space** pauses automatic orbit. **F** enables OpenGL post-processing.

## Choose a renderer

Windowed games try OpenGL automatically. Headless runs default to the software renderer, which is helpful for repeatable captures. The 3D software preview supports depth, textures, lighting, and fog. GPU post-processing, shadow maps, and extra PBR texture maps require OpenGL. See the [renderer guide](docs/game.md#renderer-selection) for offscreen OpenGL setup.

## Run a headless replay

The PNG contains the final frame at the logical resolution.

## Test and integrate

Run `ctest --test-dir build --output-on-failure -j 2` to test the runtime and compare source, bytecode, optimized native, and checked native executions. Graphics suites capture both software and OpenGL output. They run with virtual displays or headless drivers, without a physical display or speakers. See the [measured game replay results](docs/performance.md) for the 0.1.0 and 0.1.1 comparison.

For embedding, the [C++ host](examples/host) renders bytecode using the installed SDK. See the [development guide](CONTRIBUTING.md) for dependency pins, sanitizers, and packaging.

## License and security

Castrel Engine, [RookLang](https://github.com/Fanorisky/RookLang), and [CastleVM](https://github.com/Fanorisky/CastleVM) (including the pinned `deps/RookLang.tar.gz` and nested `deps/CastleVM.tar.gz` archives) are licensed under the [MIT license](LICENSE). Vendored `cgltf`/`jsmn`, build-time `nlohmann/json`, bundled `DejaVu Sans` fonts, and external runtime dependencies are documented in [third-party notices](THIRD_PARTY_NOTICES.md).

See [SECURITY.md](SECURITY.md) for vulnerability reporting guidance.
