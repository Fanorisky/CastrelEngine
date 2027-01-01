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
  <a href="CHANGELOG.md">Release notes</a> ·
  <a href="ROADMAP.md">Roadmap</a>
</p>

<p align="center">
  <a href="examples/lentera"><img src="docs/media/lentera.webp" width="31%" alt="A small figure with a glowing lantern in a dark cave"></a>
  <a href="examples/gust"><img src="docs/media/gust.webp" width="31%" alt="A dandelion seed above painted hills"></a>
  <a href="examples/mercusuar"><img src="docs/media/mercusuar.webp" width="31%" alt="A lighthouse that sweeps its beam over a bay at night"></a>
</p>

Castrel combines a fixed-step Rook game loop with 2D scenes, a 3D renderer, input, UI, audio, assets, and save data. Develop in Rook source or CastleVM bytecode, then make optimized native builds with the same game API. It draws with OpenGL or in software, also without a display.

## Install

[Edit a game in your browser](https://fanorisky.github.io/CastrelEngine/playground.html) or [play the examples](https://fanorisky.github.io/CastrelEngine/showcase.html).

[Castrel 0.6.0](https://github.com/Fanorisky/CastrelEngine/releases/tag/v0.6.0) includes Rook, CastleVM, game examples and the web and Android runtimes. Use one of the installers below, or build from source on [Linux](#build-on-linux) or [Windows](#windows).

On **Linux x86_64**, install the libraries and run the installer. The SDK runs on Ubuntu 24.04, Debian 13 or newer.

```sh
sudo apt install curl libgl1 libegl1 libpng16-16t64 libfreetype6 libsndfile1
curl -fsSL https://fanorisky.github.io/CastrelEngine/install.sh | sh
```

On **64-bit Windows 10 or newer**, run this in PowerShell.

```powershell
irm https://fanorisky.github.io/CastrelEngine/install.ps1 | iex
```

Both installers check the download and install it in your home directory under `.castrel`. Open a new terminal, run `rook --version` and [create a game](#create-a-game). Web builds work immediately. For Android, [install a JDK and the Android SDK](https://fanorisky.github.io/CastrelEngine/guide/android.html#set-up-once).

| 0.6.0 download | SHA-256 |
| --- | --- |
| [Linux x86_64 SDK](https://github.com/Fanorisky/CastrelEngine/releases/download/v0.6.0/castrel-0.6.0-linux-x86_64.tar.gz) | [Linux checksums](https://github.com/Fanorisky/CastrelEngine/releases/download/v0.6.0/castrel-0.6.0-SHA256SUMS.txt) |
| [Windows x86_64 SDK](https://github.com/Fanorisky/CastrelEngine/releases/download/v0.6.0/castrel-0.6.0-windows-x86_64.zip) | [Windows checksum](https://github.com/Fanorisky/CastrelEngine/releases/download/v0.6.0/castrel-0.6.0-windows-SHA256SUMS.txt) |
| [Source with Rook and CastleVM](https://github.com/Fanorisky/CastrelEngine/releases/download/v0.6.0/castrel-0.6.0-source.tar.gz) | [Source checksum](https://github.com/Fanorisky/CastrelEngine/releases/download/v0.6.0/castrel-0.6.0-SHA256SUMS.txt) |

## Build on Linux

Use a C11 and C++20 toolchain, CMake 3.20 or newer, SDL3, libpng, libjpeg, FreeType, libsndfile, OpenGL, EGL headers, and nlohmann/json 3.9 or newer. The tests use Python 3.9 or newer and Pillow. On Debian 13 or Ubuntu 26.04, install the dependencies with this command.

```sh
sudo apt install build-essential cmake ninja-build git pkg-config python3 \
  libsdl3-dev libpng-dev libjpeg-dev libfreetype-dev libsndfile1-dev \
  libgl-dev libegl-dev nlohmann-json3-dev python3-pil \
  libgl1-mesa-dri xvfb xauth
```

Clone Castrel with its Rook and CastleVM submodules, build the SDK and run a game. GitHub's automatic source ZIP omits submodules.

```sh
git clone --recurse-submodules https://github.com/Fanorisky/CastrelEngine.git
cd CastrelEngine
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 2
export PATH="$PWD/build:$PATH"
rook run examples/lentera
```

Use the arrow keys to move and **Space** to jump. On a machine without a display, use the [headless replay](#run-a-headless-replay).

After pulling updates, run `git submodule update --init --recursive` and rebuild with `cmake --build build -j 2`.

The SDK uses a common CastleVM runtime for the desktop CLI, WebGL2 and
Android. Rook writes RBC 9 and reads earlier bytecode. Rebuild old games
from source before using new language or runtime features. An SDK with the
web runtime builds browser games with `rook build --target web`. See
[Web builds](https://github.com/Fanorisky/CastrelEngine/tree/main/web) and
[Android builds](https://github.com/Fanorisky/CastrelEngine/tree/main/android).

## Windows

Use the UCRT64 terminal in MSYS2. Follow the [Windows setup instructions](https://fanorisky.github.io/CastrelEngine/guide/installation.html#windows-source-build) to install the compiler, libraries and nlohmann/json headers. In the same terminal, build Castrel and render a picture of Chess.

```sh
git clone --recurse-submodules https://github.com/Fanorisky/CastrelEngine.git
cd CastrelEngine
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++
cmake --build build -j 2
export PATH="$PWD/build:$PATH"
rook run examples/chess --headless --frames 4 --screenshot build/chess.png
```

## Create a game

```sh
rook new demo --game
rook test demo
rook run demo --watch
```

Move the purple square with **Left** and **Right**. Change the movement speed in `demo/src/main.rk` and save. The development runner applies compatible code changes at a frame boundary. Press **Esc** to close the game.

The [starter project](templates/game.rk) includes input, rendering, and a test for the screen edges. To create a native executable with its assets, run `rook bundle demo -o dist/demo` and start `dist/demo/demo`.

Native builds default to `-O2`. Try `rook bundle demo -O3 --lto -o dist/tuned` with a matching compiler and linker. Compare frame times with the same recorded input before choosing release flags. Reserve `--cpu-native` for machines with the CPU features of the build host.

## Examples

| Project | Run from the repository root | Focus |
| --- | --- | --- |
| [Shader gallery](examples/shaders) | `rook run examples/shaders` | Shaders that build on each other, values for each block, and screen effects that switch |
| [Swarm](examples/swarm) | `rook run examples/swarm` | A hundred thousand sparks that kernels move and draw on the GPU |
| [Gust](examples/gust) | `rook run examples/gust` | A painted 2D game with wind drawn by finger and thousands of grass blades |
| [Mercusuar](examples/mercusuar) | `rook run examples/mercusuar` | A 3D lighthouse game with baked light, a stormy sea and a beam in the mist |
| [Lentera](examples/lentera) | `rook run examples/lentera` | 2D light with soft shadows, water, mist and heat, tuned for cheap phones |
| [Chess](examples/chess) | `rook run examples/chess` | Chess for two on one screen, with complete rules checked against known move counts |
| [Pinfall](docs/plugins.md) | `rook run examples/physics --offline --frozen --trust-plugins` | Box2D simulation, SQLite transactions and mathx with a versioned frame adapter |
| [Bridge](examples/bridge) | `rook run examples/bridge --target android` | Java code of a game that shares text and shows a notification |
| [GPU Scene](examples/gpu-scene.rk) | `rook run examples/gpu-scene.rk --assets examples/gpu-scene/assets` | OBJ loading, scene lighting, and instanced mesh rendering |
| [glTF fixtures](tests/gltf.py) | `ctest --test-dir build -R gltf_api` | Static glTF 2.0 and GLB import on both renderers and all language targets |

## Choose a renderer

Run `rook run examples/mercusuar --renderer gl --render-stats` to request OpenGL 3.3 Core and print the driver and draw counts. Windowed games try OpenGL automatically. Headless runs default to the software renderer, which is helpful for repeatable captures. The 3D software preview supports depth, textures, lighting, and fog. GPU post-processing, shadow maps, and extra PBR texture maps require OpenGL. See the [renderer guide](docs/game.md#renderer-selection) for offscreen OpenGL setup.

## Run a headless replay

```sh
rook run examples/lentera --headless --renderer gl --frames 300 \
  --input examples/lentera/clear.input --screenshot build/lentera.png
```

The PNG contains the final frame at the logical resolution.

## Test and integrate

Run `ctest --test-dir build --output-on-failure -j 2` to test the runtime and compare source, bytecode, optimized native, and checked native executions. Graphics suites capture both software and OpenGL output. They run with virtual displays or headless drivers, without a physical display or speakers. See the [performance measurements](docs/performance.md) for times per frame.

For embedding, the [C++ host](examples/host) renders bytecode using the installed SDK. See the [development guide](CONTRIBUTING.md) for dependency pins, sanitizers, and packaging.

## License and security

Castrel Engine, [RookLang](https://github.com/Fanorisky/RookLang), and [CastleVM](https://github.com/Fanorisky/CastleVM) are licensed under the [MIT license](LICENSE). Mbed TLS, llhttp, vendored `cgltf`/`jsmn`, build-time `nlohmann/json`, bundled `DejaVu Sans` fonts, and external runtime dependencies are documented in [third-party notices](THIRD_PARTY_NOTICES.md).

See [SECURITY.md](SECURITY.md) for vulnerability reporting guidance.
