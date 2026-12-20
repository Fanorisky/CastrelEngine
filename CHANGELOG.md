# Changelog

## Unreleased

- Render windowed games through OpenGL 3.3 Core with batched canvas commands, depth-tested triangles, and logical-resolution screenshots. Select `auto`, `gl`, or `software` with `--renderer`.

- Build against Rook with native scalar and record optimizations, contiguous local buffers, and optional single-precision `Float32` values.
- Run RBC 4 games on CastleVM with reusable call frames and specialized value operations.
- Support `-O2`, `-O3`, `--lto`, and `--cpu-native` for native builds and bundles.
- Load indexed OBJ meshes and render 3D scenes with instances, materials, lighting, fog, and directional shadows.
- Preview indexed 3D scenes with the software renderer using perspective projection, depth testing, and lighting.

## 1.0.0

Castrel Engine provides a Linux game SDK with a Rook compiler, a game-enabled CastleVM, and a native build toolchain.

### Engine

- Run a fixed-step game loop with scenes, keyboard and mouse input, and frame-boundary code reloads.
- Draw 2D primitives, bitmap text, sprites, animated PNG atlases, and tile maps.
- Render flat-shaded meshes with an orbit camera, near-plane clipping, and a software depth buffer.
- Play WAV files and synthesized tones through a 16-voice mixer.
- Connect typed signals and schedule delayed or repeating actions with cooperative coroutines.

### Tools and examples

- Create a game with `rook new demo --game`, test it in isolation, and package a native executable with assets.
- Replay recorded input without a display and export the final canvas as a PNG.
- Explore [Moonkeep](examples/moonkeep), [Neon Relay](docs/relay.md), and [Citadel](examples/citadel.rook). The SDK includes native builds of all three.
- Render a scene from a [C++ application](examples/host) using the installed CMake packages.
