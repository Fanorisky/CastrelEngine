# Developing Castrel Engine

Start with the [build instructions](README.md#build-on-linux). The engine combines Rook modules with a C++ platform linked into the compiler, VM, and native runtime.

## Source layout

| Component | Responsibility |
| --- | --- |
| [lib/game.rook](lib/game.rook) | Game loop, scenes, 2D geometry, cameras, sprites, tile maps |
| [lib/game](lib/game) | Typed signals and a cooperative task scheduler |
| [lib/three.rook](lib/three.rook) | 3D geometry and projection through an orbit camera |
| [src/runtime/platform.cpp](src/runtime/platform.cpp) | SDL2 window, input, frame pacing, textures, and screenshots |
| [src/graphics](src/graphics) | OpenGL context, shader programs, framebuffers, and drawing |
| [src/runtime/raster.hpp](src/runtime/raster.hpp) | Triangle clipping, rasterization, and depth testing |
| [src/runtime/audio.hpp](src/runtime/audio.hpp) | WAV playback and tone mixing |
| [templates/game.rook](templates/game.rook) | Starter program for `rook new --game` |

## Dependencies

The default configuration verifies the SHA-256 digest in `deps/RookLang.cmake` before extracting `deps/RookLang.tar.gz` into the build tree. The archive includes the compiler build inputs, standard library, and Rook's own CastleVM source pin. With the system prerequisites installed, a build needs no access to another repository.

For changes across projects, select local checkouts explicitly. Either override can be omitted to keep its pinned dependency.

```sh
cmake -S . -B build-local -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCASTREL_ROOK_SOURCE="$PWD/../RookLang" \
  -DROOK_CASTLEVM_SOURCE="$PWD/../CastleVM"
cmake --build build-local -j 2
ctest --test-dir build-local --output-on-failure -j 2
```

To package a committed Rook revision, run `tools/pin-rook.sh ../RookLang HEAD` or replace `HEAD` with a commit ID. The script exports only the files used by the build. Review the recorded revision, commit the archive and lock file together, and exercise the pinned configuration in a fresh build directory.

## Test rendering and behavior

```sh
ctest --test-dir build -R 'game|relay|graphics|opengl' --output-on-failure
ctest --test-dir build -R 'template|documentation' --output-on-failure
ctest --test-dir build --output-on-failure -j 2
```

[Integration tests](tests/integration.py) compare the final game state and PNG output for source, bytecode, and native runs. They also use SDL dummy drivers to exercise window and audio paths without a display or speakers. The [module tests](tests/cases) cover events, tasks, and vector operators. Include a short replay when changing timing or input handling so the behavior can be reproduced.

Run the instrumented build separately.

```sh
cmake -S . -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCASTREL_SANITIZE=ON
cmake --build build-asan -j 2
ctest --test-dir build-asan --output-on-failure -j 2
```

## Regenerate example assets

The PNG and WAV assets are checked in. Their generators are optional targets. Generate into a separate directory to inspect changes before replacing assets.

```sh
cmake --build build --target moonkeep_art relay_art
build/moonkeep_art build/moonkeep-assets
build/relay_art build/relay-assets
diff -qr examples/moonkeep/assets build/moonkeep-assets
diff -qr examples/relay/assets build/relay-assets
```

The generators use [shared drawing routines](tools/pixel_art.hpp), [Moonkeep art](tools/moonkeep_art.cpp), and [Neon Relay art](tools/relay_art.cpp).

## Install and embed

Install into a dedicated prefix so that the game-enabled compiler, VM, modules, and platform are selected together. The [C++ example](examples/host/render.cpp) uses the installed CastleVM package to render eight frames of Citadel.

```sh
cmake --install build --prefix "$PWD/build/sdk"
cmake -S examples/host -B build/host -G Ninja \
  -DCMAKE_PREFIX_PATH="$PWD/build/sdk"
cmake --build build/host
build/sdk/bin/rook build examples/citadel.rook -o build/citadel.rbc
build/host/render build/citadel.rbc build/citadel.png
```

The SDK exports `CastrelEngine::castrel_platform`. Applications linking `CastleVM::castle` from this installation receive the platform, SDL2, OpenGL, and PNG dependencies through CMake.

## Package a Linux SDK

Run `tools/package.sh build dist` from a Release checkout. The output includes the source archive, an SDK with all three native demos, and a SHA-256 manifest. Verify it with `(cd dist && sha256sum -c castrel-1.0.0-SHA256SUMS.txt)`. The `sdk_distribution` test moves the extracted SDK, builds a project and an external C++ host, and runs both recorded games.
