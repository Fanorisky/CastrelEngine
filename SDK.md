# Castrel Engine SDK

The SDK includes the Rook compiler, CastleVM, Castrel's game modules, C and C++ development files, and demos with their source and assets. The Linux archive also has five of them as native games. Keep the extracted directory intact.

## Requirements

The Windows SDK runs on 64-bit Windows 10 or newer and contains its libraries. The Linux SDK runs on x86_64 systems with glibc 2.38 and libstdc++ from GCC 13.2 or newer. Every release is tested on clean installations of Ubuntu 24.04 and Debian 13. SDL3 and libjpeg are built in. Games need OpenGL, libpng, FreeType and libsndfile from the system.

```sh
sudo apt install libgl1 libegl1 libpng16-16t64 libfreetype6 libsndfile1
```

<p align="center">
  <img src="docs/media/gameplay.png" width="31%" alt="Moonkeep platform game">
  <img src="docs/media/workshop.png" width="31%" alt="Castrel Workshop with a glowing particle emitter">
  <img src="docs/media/cloudstep.png" width="31%" alt="Cloudstep floating observatory">
</p>

## Play a demo

Run commands from the extracted SDK directory.

| Command | Controls |
| --- | --- |
| `games/moonkeep/moonkeep` | Enter to start, Left and Right or a controller stick to move, Space or A to jump, on-screen controls with touch |
| `games/relay/relay` | Enter to start, Left and Right to change lanes |
| `games/citadel/citadel` | Arrow keys to orbit, Space to toggle automatic rotation |
| `games/workshop/workshop` | Tab to focus controls, arrows or a controller stick to move, Space or A to pulse |
| `games/cloudstep/cloudstep` | Arrow keys or a controller stick to orbit, drag to look, wheel to zoom, F to apply OpenGL filters |

In Moonkeep and Neon Relay, press **P** to pause and **R** to restart. Moonkeep saves its best complete run and the music setting. **Esc** exits the demos.

For a machine without a display, render a recorded run to PNG.

```sh
games/relay/relay --headless --frames 820 \
  --input examples/relay/perfect.input --screenshot relay.png

games/cloudstep/cloudstep --headless --renderer gl --frames 42 \
  --input examples/gltf-gallery/orbit.input --screenshot cloudstep.png
```

## Create a game

For a working native plugin example, see [Pinfall](docs/plugins.md). The SDK ships its Rook sources, frame adapter and offline dependencies. The first run builds the trusted plugins with your local toolchain.

Set your shell path to the tools in this SDK. Leave `ROOK_HOME` unset for automatic detection.

```sh
export PATH="$PWD/bin:$PATH"
rook new demo --game
rook test demo
rook run demo --watch
```

For native development, install a C11 and C++20 toolchain with the OpenGL, PNG, FreeType, and libsndfile development libraries. On Debian or Ubuntu, use `sudo apt install build-essential libgl-dev libpng-dev libfreetype-dev libsndfile1-dev`. Players of a native build need the libraries listed above and a system at least as new as the one that built it.

```sh
rook bundle demo -o dist/demo
dist/demo/demo
```

On Windows, build native games in the [MSYS2](https://www.msys2.org/) MINGW64 shell with the packages of the [source build](https://github.com/Fanorisky/CastrelEngine#windows). Running, testing and web builds need nothing else.

Play the same game in a browser, or build a directory to upload to a web host. This needs no extra tools.

```sh
rook run demo --target web
rook build demo --target web
```

Read the [engine guide](docs/game.md), [Neon Relay walkthrough](docs/relay.md), and [release notes](CHANGELOG.md). Workshop and Cloudstep include the DejaVu Sans font and its license in their asset directories. For a different CPU architecture or incompatible system libraries, rebuild from the [source archive](README.md).

## Install packages offline

This SDK includes Rook 3.0, CastleVM with RBC 9 support, the registry in
`share/rook/registry`, and a Git bundle for `scoreboard@1.0.0`. With Git
installed, run these commands from a game project.

```sh
rook search score --offline
rook add registry:scoreboard@1.0.0 --offline
rook install --frozen --offline
```

## License and included components

Castrel Engine, RookLang, and CastleVM are licensed under the [MIT license](LICENSE). Mbed TLS, llhttp, vendored `cgltf`/`jsmn`, header-only `nlohmann/json`, bundled `DejaVu Sans` fonts, and external runtime dependencies are documented in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

See [SECURITY.md](SECURITY.md) for vulnerability reporting guidance.
