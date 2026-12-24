# Quick start

Castrel uses Rook for game code and CastleVM for development. Install the Linux SDK or build it from source first.

## Build the SDK

Install SDL3 and the other dependencies in the
[build guide](https://github.com/Fanorisky/CastrelEngine#build-on-linux).
In a Git checkout, run `git submodule update --init --recursive` to fetch
Rook 2.0 and CastleVM. The release source package already includes them.
Run the following commands from the CastrelEngine directory.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 2
export PATH="$PWD/build:$PATH"
```

For a relocatable installation, see the [Linux SDK guide](/reference/sdk).

## Create your first game

```sh
rook new demo --game
rook test demo
rook run demo --watch
```

Use the left and right arrow keys to move the square. Edit the movement speed in `demo/src/main.rook` and save to try hot reload.

## How the loop works

- `update(dt)` advances game logic with the simulation time step.
- `draw()` renders the current state.
- `run()` opens the window and starts the loop.

Try the [samples](/samples/) in your browser, then continue with the [engine guide](/reference/engine-guide) for scenes, input, audio and 3D.
