# Developing Castrel Engine

Start with the [build instructions](README.md#build-on-linux). Windows desktop builds use the MinGW-w64 steps in the README. The engine combines Rook modules with a C++ platform linked into the compiler, VM, and native runtime.

## Changes and compatibility

Public gameplay modules under `lib/game` and `lib/three`, the `rook` game commands, and the installed `CastrelEngine::castrel_platform` target are compatibility surfaces. Additive changes may ship in a minor release; breaking changes require a major version and a migration note in `CHANGELOG.md`. Bug fixes that preserve those contracts may ship in a patch release.

Keep pull requests focused. Include a reproduction or user-visible behavior, update the relevant example or documentation, and run the tests for the affected subsystem. Changes to shared runtime behavior should run the source, CastleVM, and native integration paths. The existing CI runs the complete suite on GCC Release and Clang with sanitizers.

Castrel's original source and documentation use the [MIT license](LICENSE). Preserve the notices for vendored code and bundled assets; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) and the license files beside those materials. See [SECURITY.md](SECURITY.md) for vulnerability reporting.

## Source layout

| Component | Responsibility |
| --- | --- |
| [lib/game.rook](lib/game.rook) | Game loop, lifecycle, 2D scene graph, geometry, transforms, sprites, and tiles |
| [lib/game](lib/game) | Input, animation, assets, audio, cameras, events, graphics, math, particles, saves, states, tasks, text, tiles, and UI |
| [lib/three.rook](lib/three.rook) and [lib/three](lib/three) | 3D models, scene graphs, cameras, lights, PBR, particles, environments, and post-processing |
| [src/runtime](src/runtime) | SDL3 input, simulation pacing, audio mixing, asynchronous asset decoding, fonts, persistence, and Rook extensions |
| [src/graphics](src/graphics) | Software canvas, OpenGL 3.3 pipeline, indexed geometry, scene batching, glTF import, shaders, and render targets |
| [src/runtime/raster.hpp](src/runtime/raster.hpp) | Triangle clipping, software rasterization, and depth testing |
| [templates/game.rook](templates/game.rook) | Starter program for `rook new --game` |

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
ctest --test-dir build -R 'game|relay|graphics|opengl|workshop_demo|gltf_gallery' --output-on-failure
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

## Regenerate example assets

Moonkeep and Neon Relay contain generated PNG and WAV assets. Their native generators write to a separate directory so you can inspect the result before replacing checked-in files.

```sh
cmake --build build --target moonkeep_art relay_art
build/moonkeep_art build/moonkeep-assets
build/relay_art build/relay-assets
diff -qr examples/moonkeep/assets build/moonkeep-assets
diff -qr examples/relay/assets build/relay-assets
```

The generators use [shared drawing routines](tools/pixel_art.hpp), [Moonkeep art](tools/moonkeep_art.cpp), and [Neon Relay art](tools/relay_art.cpp).

Workshop and Cloudstep include DejaVu Sans and `DejaVu-LICENSE.txt` in their asset directories. Regenerate Cloudstep's GLB and panorama with Python and Pillow.

```sh
python3 examples/gltf-gallery/build_asset.py
```

Keep the license file with DejaVu Sans when redistributing either demo.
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

The SDK exports `CastrelEngine::castrel_platform`. Applications linking `CastleVM::castle` from this installation receive the platform, SDL3, OpenGL, PNG, JPEG, FreeType, libsndfile, and JSON dependencies through CMake.

## Package a Linux SDK

Run `tools/package.sh build dist` from a Release checkout. The output includes the source archive, an SDK with all five native demos, and a SHA-256 manifest. Verify it with `(cd dist && sha256sum -c castrel-1.1.0-SHA256SUMS.txt)`. The `sdk_distribution` test relocates the SDK, builds a project and an external C++ host, and exercises each bundled game. Before tagging a public release, run `tools/check-release-clearance.sh` with curl, jq and network access. The gate checks license files, third-party notices and the current GitHub reporting channel before packaging or uploading artifacts. See [release readiness](docs/release-readiness.md) for current exit criteria and open owner decisions.
