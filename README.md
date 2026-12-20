<p align="center">
  <img src="docs/media/castrel.svg" alt="Castrel Engine logo" width="104" height="104">
</p>

<h1 align="center">Castrel Engine</h1>

<p align="center">
  A 2D and 3D game engine for <a href="https://github.com/Fanorisky/RookLang">Rook</a>.
  Run games on <a href="https://github.com/Fanorisky/CastleVM">CastleVM</a> or build native executables.
</p>

<p align="center">
  <a href="docs/game.md">Engine guide</a> ·
  <a href="docs/relay.md">Neon Relay walkthrough</a> ·
  <a href="CONTRIBUTING.md">Development</a> ·
  <a href="CHANGELOG.md">Changelog</a>
</p>

<p align="center">
  <a href="examples/moonkeep"><img src="docs/media/gameplay.png" width="32%" alt="Moonkeep platforming among rooftops and lanterns"></a>
  <a href="examples/relay"><img src="docs/media/relay-play.png" width="32%" alt="A Neon Relay courier collecting a gold cell"></a>
  <a href="examples/citadel.rook"><img src="docs/media/citadel.png" width="32%" alt="Citadel's 3D towers against a sunset sky"></a>
  <a href="examples/gpu-scene.rook"><img src="docs/media/citadel.png" width="32%" alt="A grid of colored 3D cubes rendered as mesh instances"></a>
</p>

Castrel provides a fixed-step game loop, scene management, sprite animation, tile maps, audio, input replays, and OpenGL and software renderers for 2D drawing and 3D meshes. The SDK builds the Rook compiler and CastleVM with the same platform implementation, so you can develop, test, and package a game from this repository alone.

## Build on Linux

Use a C11 and C++20 toolchain, CMake 3.20 or newer, SDL2, libpng, OpenGL, EGL headers, and nlohmann/json 3.9 or newer. The tests use Python 3.9 or newer. On Debian or Ubuntu, install the dependencies with the following command.

```sh
sudo apt install build-essential cmake ninja-build python3 \
  libsdl2-dev libpng-dev libgl-dev libegl-dev nlohmann-json3-dev \
  libgl1-mesa-dri xvfb xauth
```

Build the SDK and run a game.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 2
export PATH="$PWD/build:$PATH"
rook run examples/moonkeep
```

Press **Enter** to start, use the **arrow keys** to move, and press **Space** to jump. On a machine without a display, use the [headless replay](#run-a-headless-replay).

## Create a game

```sh
rook new demo --game
rook test demo
rook run demo --watch
```

Move the purple square with **Left** and **Right**. Change the movement speed in `demo/src/main.rook` and save the file. Castrel applies compatible changes at a frame boundary. Press **Esc** to close the game.

The [starter project](templates/game.rook) includes an input handler, drawing code, and a test for the screen edges. To create a native executable with its assets, run `rook bundle demo -o dist/demo` and start `dist/demo/demo`.

Native builds default to `-O2`. Try `rook bundle demo -O3 --lto -o dist/tuned` with a matching compiler and linker. Compare frame times on a recorded run before choosing release flags. Reserve `--cpu-native` for machines with the same processor features as the build host.

## Examples

| Project | Run from the repository root | What to explore |
| --- | --- | --- |
| [Moonkeep](examples/moonkeep) | `rook run examples/moonkeep` | Platform movement, tile collisions, camera tracking, and animated sprites |
| [Neon Relay](examples/relay) | `rook run examples/relay` | A rhythm game with typed events, scheduled tasks, and a recorded perfect run |
| [Citadel](examples/citadel.rook) | `rook run examples/citadel.rook` | A 3D scene with an orbit camera, flat shading, and depth testing |
| [GPU Scene](examples/gpu-scene.rook) | `rook run examples/gpu-scene.rook --assets examples/gpu-scene/assets` | OBJ loading, scene lighting, and instanced mesh rendering |

## Select a renderer

Run `rook run examples/citadel.rook --renderer gl --render-stats` to request OpenGL 3.3 Core and print the driver and draw counts. Windowed games try OpenGL automatically. Headless runs default to the software renderer for repeatable captures. See the [renderer guide](docs/game.md#renderer-selection) for offscreen OpenGL.

## Run a headless replay

```sh
rook run examples/relay --headless --frames 820 \
  --input examples/relay/perfect.input --screenshot build/relay.png
```

A perfect run prints `Neon Relay clear: 12/12 CELLS    BEST COMBO 12`. The PNG contains the final frame at the game's logical resolution. The [walkthrough](docs/relay.md) traces one beat from input to collision and rendering.

## Test and integrate

Run `ctest --test-dir build --output-on-failure -j 2` to compare replays, exercise the platform, and verify the documented examples. The tests run without a physical display or audio device.

For embedding, the [C++ host](examples/host) renders bytecode to a PNG using the installed SDK. See the [development guide](CONTRIBUTING.md) for installation, dependency overrides, and packaging.
