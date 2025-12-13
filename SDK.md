# Castrel Engine SDK for Linux

The SDK contains the Rook compiler, CastleVM, Castrel's game modules, C and C++ development files, and three native demos with source and assets. Keep the extracted directory intact. The executables require compatible OpenGL, SDL2, libpng, and C++ runtime libraries.

<p align="center">
</p>

## Play a demo

Run a command from the extracted SDK directory.

| Command | Controls |
| --- | --- |

**Esc** exits any demo.

For a machine without a display, render a recorded run to a PNG.

## Create a game

Set your shell's path to the tools in this SDK. Leave `ROOK_HOME` unset for automatic detection.

```sh
export PATH="$PWD/bin:$PATH"
rook new demo --game
rook test demo
rook run demo --watch
```

For native builds, install a C11 and C++20 toolchain with the OpenGL, SDL2, and libpng development libraries. On Debian or Ubuntu, use `sudo apt install build-essential libgl-dev libsdl2-dev libpng-dev`.

```sh
rook bundle demo -o dist/demo
dist/demo/demo
```

For a different CPU architecture or incompatible system libraries, use the source archive and follow its README.
