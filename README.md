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
  <a href="docs/relay.md">Neon Relay walkthrough</a> ·
  <a href="SDK.md">Linux SDK</a> ·
  <a href="CONTRIBUTING.md">Development</a> ·
  <a href="CHANGELOG.md">Release notes</a>
</p>

<p align="center">
  <a href="examples/moonkeep"><img src="docs/media/gameplay.png" width="31%" alt="Moonkeep platforming among rooftops and lanterns"></a>
  <a href="examples/workshop"><img src="docs/media/workshop.png" width="31%" alt="Castrel Workshop particle editor with keyboard and gamepad UI"></a>
  <a href="examples/gltf-gallery"><img src="docs/media/cloudstep.png" width="31%" alt="Cloudstep floating observatory rendered from a static glTF scene"></a>
</p>

Castrel combines a fixed-step Rook game loop with 2D scenes, a 3D renderer, input, UI, audio, assets, and save data. Develop in Rook source or CastleVM bytecode, then make optimized native builds with the same game API. Software and OpenGL rendering support reproducible headless runs.

## Install

On Linux x86_64, run this in a terminal. It installs into `~/.castrel` without root, and includes Rook.

```sh
sudo apt install curl libgl1 libegl1 libpng16-16t64 libfreetype6 libsndfile1
curl -fsSL https://fanorisky.github.io/CastrelEngine/install.sh | sh
```

On Windows, use PowerShell. The download contains every library that games need.

```powershell
irm https://fanorisky.github.io/CastrelEngine/install.ps1 | iex
```

Then [create a game](#create-a-game). `rook upgrade` installs the newest release later, `rook upgrade --check` only looks for one, and `rook upgrade --version X.Y.Z` selects one. The Linux archive needs Ubuntu 24.04, Debian 13 or a newer system.

## Build on Linux

Clone Castrel with its Rook 3 and CastleVM submodules.

```sh
git clone --recurse-submodules https://github.com/Fanorisky/CastrelEngine.git
cd CastrelEngine
```

After pulling updates, run `git submodule update --init --recursive`.
The source tarball created by `tools/package.sh` includes both dependencies
and the offline package registry. GitHub's automatic source ZIP omits submodules.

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
rook run examples/moonkeep
```

Press **Enter** to start. Use **Left** and **Right** to move, then press **Space** to jump. On a machine without a display, use the [headless replay](#run-a-headless-replay).

The SDK uses a common CastleVM runtime for the desktop CLI, WebGL2 and
Android. Rook writes RBC 9 and reads earlier bytecode. Rebuild old games
from source before using new language or runtime features. An SDK with the
web runtime builds browser games with `rook build --target web`. See
[Web builds](https://github.com/Fanorisky/CastrelEngine/tree/main/web) and
[Android builds](https://github.com/Fanorisky/CastrelEngine/tree/main/android).

### Windows

Build from source in an MSYS2 MinGW-w64 shell. Install GCC, CMake, Ninja,
SDL3, libpng, libjpeg-turbo, FreeType, libsndfile, pkgconf, nlohmann-json,
and Python. The Windows CI job uses that toolchain. The resulting `rook.exe`
and `castlevm.exe` use the MinGW runtime.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++
cmake --build build -j 2
./build/rook.exe run examples/relay --headless --frames 820 \
  --input examples/relay/perfect.input
```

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
| [Moonkeep](examples/moonkeep) | `rook run examples/moonkeep` | The reference game: scenes, asset manager, keyboard, gamepad and touch actions, music, saved records, and a pause menu |
| [Shader gallery](examples/shaders) | `rook run examples/shaders` | Shaders that build on each other, values for each block, and screen effects that switch |
| [Swarm](examples/swarm) | `rook run examples/swarm` | A hundred thousand sparks that kernels move and draw on the GPU |
| [Night Market](examples/nightmarket) | `rook run examples/nightmarket` | A Tiled map, ghosts that find their way, two languages, a custom shader, and multiplayer with a Rook server |
| [Gust](examples/gust) | `rook run examples/gust` | A painted 2D game with wind drawn by finger and thousands of grass blades |
| [Mercusuar](examples/mercusuar) | `rook run examples/mercusuar` | A 3D lighthouse game with baked light, a stormy sea and a beam in the mist |
| [Lentera](examples/lentera) | `rook run examples/lentera` | 2D light with soft shadows, water, mist and heat, tuned for cheap phones |
| [Bottle](examples/bottle) | `rook run examples/bottle` | Liquid in glass that follows the tilt of a phone, with sharpness that adapts to the device |
| [Neon Relay](examples/relay) | `rook run examples/relay` | A rhythm game with typed events, scheduled tasks, audio, and a perfect-run replay |
| [Pinfall](docs/plugins.md) | `rook run examples/physics --offline --frozen --trust-plugins` | Box2D simulation, SQLite transactions and mathx with a versioned frame adapter |
| [Castrel Workshop](examples/workshop) | `rook run examples/workshop` | Unicode text entry, themed UI, keyboard and gamepad focus, input maps, and particles |
| [Cloudstep Observatory](examples/gltf-gallery) | `rook run examples/gltf-gallery` | A 153-node GLB scene, PBR materials, lights, a skybox, 3D particles, and OpenGL post-processing |
| [Bridge](examples/bridge) | `rook run examples/bridge --target android` | Java code of a game that shares text and shows a notification |
| [Citadel](examples/citadel.rook) | `rook run examples/citadel.rook` | A software-rasterized 3D scene with an orbit camera and depth testing |
| [GPU Scene](examples/gpu-scene.rook) | `rook run examples/gpu-scene.rook --assets examples/gpu-scene/assets` | OBJ loading, scene lighting, and instanced mesh rendering |
| [glTF fixtures](tests/gltf.py) | `ctest --test-dir build -R gltf_api` | Static glTF 2.0 and GLB import on both renderers and all language targets |

Cloudstep uses **Left** and **Right** or an analog stick to orbit, **Up** and **Down** to adjust its angle, and the wheel to zoom. Drag with the primary mouse button to look around. **Space** pauses automatic orbit. **F** enables OpenGL post-processing.

## Choose a renderer

Run `rook run examples/gltf-gallery --renderer gl --render-stats` to request OpenGL 3.3 Core and print the driver and draw counts. Windowed games try OpenGL automatically. Headless runs default to the software renderer, which is helpful for repeatable captures. The 3D software preview supports depth, textures, lighting, and fog. GPU post-processing, shadow maps, and extra PBR texture maps require OpenGL. See the [renderer guide](docs/game.md#renderer-selection) for offscreen OpenGL setup.

## Run a headless replay

```sh
rook run examples/relay --headless --frames 820 \
  --input examples/relay/perfect.input --screenshot build/relay.png
```

A perfect run prints `Neon Relay clear: 12/12 CELLS    BEST COMBO 12`. The PNG contains the final frame at the logical resolution. The [walkthrough](docs/relay.md) follows one beat through input, events, rendering, and audio.

## Test and integrate

Run `ctest --test-dir build --output-on-failure -j 2` to test the runtime and compare source, bytecode, optimized native, and checked native executions. Graphics suites capture both software and OpenGL output. They run with virtual displays or headless drivers, without a physical display or speakers. See the [measured game replay results](docs/performance.md) for the 1.0.0 and 1.1.0 comparison.

For embedding, the [C++ host](examples/host) renders bytecode using the installed SDK. See the [development guide](CONTRIBUTING.md) for dependency pins, sanitizers, and packaging.

## License and security

Castrel Engine, [RookLang](https://github.com/Fanorisky/RookLang), and [CastleVM](https://github.com/Fanorisky/CastleVM) are licensed under the [MIT license](LICENSE). Mbed TLS, llhttp, vendored `cgltf`/`jsmn`, build-time `nlohmann/json`, bundled `DejaVu Sans` fonts, and external runtime dependencies are documented in [third-party notices](THIRD_PARTY_NOTICES.md).

See [SECURITY.md](SECURITY.md) for vulnerability reporting guidance.
