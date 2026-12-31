# Developing Castrel Engine

Start with the [build instructions](README.md#build-on-linux). Windows desktop builds use the MinGW-w64 steps in the README. The engine combines Rook modules with a C++ platform linked into the compiler, VM, and native runtime.

## Changes and compatibility

Public gameplay modules under `lib/game` and `lib/three`, the `rook` game commands, and the installed `CastrelEngine::castrel_platform` target are compatibility surfaces. Avoid breaking them. When it has to happen, it goes into a minor release with a migration note in `CHANGELOG.md`.

### Versions

Castrel, Rook and CastleVM share their minor version. A minor release such as 0.6.0 comes at most once a month, and only when there is something worth telling. Bug fixes go into 0.5.1 and so on. Everything else waits in the `Unreleased` section of the changelog.

1.0.0 needs a finished game made with Castrel, three months without a breaking change, at least one user besides the maintainer, and installs and upgrades that work on Linux, Windows and Android.

Keep pull requests focused. Include a reproduction or user-visible behavior, update the relevant example or documentation, and run the tests for the affected subsystem. Changes to shared runtime behavior should run the source, CastleVM, and native integration paths. The existing CI runs the complete suite on GCC Release and Clang with sanitizers.

Castrel's original source and documentation use the [MIT license](LICENSE). Preserve the notices for vendored code and bundled assets; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) and the license files beside those materials. See [SECURITY.md](SECURITY.md) for vulnerability reporting.

## Source layout

| Component | Responsibility |
| --- | --- |
| [lib/game.rk](lib/game.rk) | Game loop, lifecycle, 2D scene graph, geometry, transforms, sprites, and tiles |
| [lib/game](lib/game) | Input, animation, assets, audio, cameras, events, graphics, math, particles, saves, states, tasks, text, tiles, and UI |
| [lib/three.rk](lib/three.rk) and [lib/three](lib/three) | 3D models, scene graphs, cameras, lights, PBR, particles, environments, and post-processing |
| [src/runtime](src/runtime) | SDL3 input, simulation pacing, audio mixing, asynchronous asset decoding, fonts, persistence, and Rook extensions |
| [src/graphics](src/graphics) | Software canvas, OpenGL 3.3 pipeline, indexed geometry, scene batching, glTF import, shaders, and render targets |
| [src/runtime/raster.hpp](src/runtime/raster.hpp) | Triangle clipping, software rasterization, and depth testing |
| [templates/game.rk](templates/game.rk) | Starter program for `rook new --game` |

## Dependencies

Run `git submodule update --init --recursive` in an existing clone.
Castrel pins RookLang in `deps/RookLang`. Rook pins CastleVM in its own
`deps/CastleVM`. CMake uses the same source paths in a recursive checkout
and the offline source package. CastleVM verifies the SHA-256 digests of
Mbed TLS and llhttp before building them. cgltf is vendored with its license.

For changes across projects, select local checkouts explicitly. Either override can be omitted to keep its pinned dependency.

```sh
cmake -S . -B build-local -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCASTREL_ROOK_SOURCE="$PWD/../RookLang" \
  -DROOK_CASTLEVM_SOURCE="$PWD/../CastleVM"
cmake --build build-local -j 2
ctest --test-dir build-local --output-on-failure -j 2
```

Run `tools/pin-rook.sh ../RookLang HEAD` to update the Rook submodule.
The script checks for the registry and nested CastleVM pin, initializes that
dependency and stages the new Git revision. Push both upstream revisions
before pushing Castrel. Review `git diff --cached --submodule` and run a fresh
build and the full tests without overrides, including `sdk_distribution`.

## Test rendering and behavior

```sh
ctest --test-dir build -R 'bundles|graphics|opengl|render' --output-on-failure
ctest --test-dir build -R 'template|documentation' --output-on-failure
ctest --test-dir build --output-on-failure -j 2
```

[Integration tests](tests/integration.py) compare input replays and output for Rook source, CastleVM bytecode, optimized native, and checked native runs. Graphics suites exercise the software and OpenGL paths. The [API suites](tests/cases) cover renderer output, UTF-8 editing, assets, input and controller replays, events, UI, and task lifecycles. Keep changes deterministic with a checked-in replay when possible.

Set `-DCASTREL_TEST_VIDEO_DRIVER=offscreen` to run the graphics suites through
SDL3 and EGL with Mesa, as in CI and release builds. They request a real GL
context and check rendered images. Use `x11` to test X11 under Xvfb with
`xauth`. The default `auto` selects X11 when both tools are installed and
sanitizers are off, and offscreen otherwise.

Run the instrumented build separately.

```sh
cmake -S . -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCASTREL_SANITIZE=ON
cmake --build build-asan -j 2
ctest --test-dir build-asan --output-on-failure -j 2
```

## Regenerate shared assets

The guide and its samples share the files in `examples/shared`. The script needs Pillow and can write to another directory for a comparison.

```sh
python3 tools/guide_art.py build/guide-assets
diff -q examples/shared build/guide-assets
```

Keep the license file with DejaVu Sans when redistributing it.

## Install and embed

Install into a dedicated prefix so that the game-enabled compiler, VM, modules, and platform are selected together. The [C++ example](examples/host/render.cpp) uses the installed CastleVM package to render eight frames of a program.

```sh
cmake --install build --prefix "$PWD/build/sdk"
cmake -S examples/host -B build/host -G Ninja \
  -DCMAKE_PREFIX_PATH="$PWD/build/sdk"
cmake --build build/host
build/sdk/bin/rook build tests/cases/particles3d.rk -o build/shapes.rbc
build/host/render build/shapes.rbc build/shapes.png
```

The SDK exports `CastrelEngine::castrel_platform`. Applications linking `CastleVM::castle` from this installation receive the platform, SDL3, OpenGL, PNG, JPEG, FreeType, libsndfile, and JSON dependencies through CMake.

For a game running inside an editor, see [game.embed](lib/game/embed.rk). The `embed` test compares the game in a tab with its own window. It also exercises software rendering and forced pixel copies. On a Linux EGL device with DMA-BUF import and export, require texture sharing with `CASTREL_EXPECT_SHARED=1 ctest --test-dir build -R '^embed$' -V`. Set `CASTREL_EXPECT_SHARED=0` when checking a driver that should fall back.

## Package a Linux SDK

Run `tools/package.sh build dist` from a Release checkout. The output includes the source archive, an SDK with all five native demos, and a SHA-256 manifest. Verify it with `(cd dist && sha256sum -c castrel-*-SHA256SUMS.txt)`. The `sdk_distribution` test relocates the SDK, builds a project and an external C++ host, and exercises each bundled game. Before tagging a public release, run `tools/check-release-clearance.sh` with curl, jq and network access. The gate checks license files, third-party notices and the current GitHub reporting channel before packaging or uploading artifacts. See [release readiness](docs/release-readiness.md) for current exit criteria and open owner decisions.
