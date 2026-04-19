# Castrel Engine SDK for Linux

The SDK includes the Rook compiler, CastleVM, Castrel's game modules, C and C++ development files, and five native demos with their source and assets. Keep the extracted directory intact. Executables need compatible SDL3, OpenGL, PNG, JPEG, FreeType, libsndfile, and C++ runtime libraries.

<p align="center">
</p>

## Play a demo

Run commands from the extracted SDK directory.

| Command | Controls |
| --- | --- |

**Esc** exits the demos.

For a machine without a display, render a recorded run to PNG.

## Create a game

For a working native plugin example, see [Pinfall](docs/plugins.md). The SDK ships its Rook sources, frame adapter and offline dependencies. The first run builds the trusted plugins with your local toolchain.

Set your shell path to the tools in this SDK. Leave `ROOK_HOME` unset for automatic detection.

```sh
export PATH="$PWD/bin:$PATH"
rook new demo --game
rook test demo
rook run demo --watch
```

For native development, install a C11 and C++20 toolchain with the SDL3, OpenGL, PNG, JPEG, FreeType, and libsndfile development libraries. On Debian or Ubuntu, use `sudo apt install build-essential libgl-dev libsdl3-dev libpng-dev libjpeg-dev libfreetype-dev libsndfile1-dev`.

```sh
rook bundle demo -o dist/demo
dist/demo/demo
```

Play the same game in a browser, or build a directory to upload to a web host. This needs no extra tools.

```sh
rook run demo --target web
rook build demo --target web
```

For a different CPU architecture or incompatible system libraries, rebuild from the [source archive](README.md).

## Install packages offline

This SDK includes Rook 0.2.2, CastleVM with RBC 8 support, the registry in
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
