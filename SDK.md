# Castrel Engine SDK for Linux

The SDK includes the Rook compiler, CastleVM, Castrel's game modules, C and C++ development files, and five native demos with their source and assets. Keep the extracted directory intact. Executables need compatible SDL2, OpenGL, PNG, JPEG, FreeType, libsndfile, and C++ runtime libraries.

<p align="center">
</p>

## Play a demo

Run commands from the extracted SDK directory.

| Command | Controls |
| --- | --- |

**Esc** exits the demos.

For a machine without a display, render a recorded run to PNG.

## Create a game

Set your shell path to the tools in this SDK. Leave `ROOK_HOME` unset for automatic detection.

```sh
export PATH="$PWD/bin:$PATH"
rook new demo --game
rook test demo
rook run demo --watch
```

For native development, install a C11 and C++20 toolchain with the SDL2, OpenGL, PNG, JPEG, FreeType, and libsndfile development libraries. On Debian or Ubuntu, use `sudo apt install build-essential libgl-dev libsdl2-dev libpng-dev libjpeg-dev libfreetype-dev libsndfile1-dev`.

```sh
rook bundle demo -o dist/demo
dist/demo/demo
```

For a different CPU architecture or incompatible system libraries, rebuild from the [source archive](README.md).
