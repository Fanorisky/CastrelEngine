# Installation

[Open the playground](/playground) to edit and run a game in your browser. You can also [play the examples](/showcase) without installing anything.

Castrel 0.6.0 is in development. To work on a local project, build Castrel from source on [Linux](#linux) or [Windows](#windows). The build includes the Rook compiler, the game libraries and CastleVM.

## Build from source

### Linux

On Debian 13 or Ubuntu 26.04, install the compiler and libraries.

```sh
sudo apt install build-essential cmake ninja-build git pkg-config python3 \
  libsdl3-dev libpng-dev libjpeg-dev libfreetype-dev libsndfile1-dev \
  libgl-dev libegl-dev nlohmann-json3-dev
```

If your distribution lacks SDL3, [build SDL3](https://github.com/libsdl-org/SDL) and pass its install directory to CMake with `-DCMAKE_PREFIX_PATH`. Continue with [Clone and build](#clone-and-build).

### Windows

Use the **UCRT64** terminal in [MSYS2](https://www.msys2.org/) for these commands and the rest of the guide.

```sh
pacman -S --needed git mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,sdl3,libpng,libjpeg-turbo,freetype,libsndfile,pkgconf,python}
```

Castrel also needs nlohmann/json 3.9 or newer. If you don't have the headers and CMake package, install them in a local directory.

```sh
git clone --depth 1 --branch v3.12.0 https://github.com/nlohmann/json.git
cmake -S json -B json-build -G Ninja -DJSON_BuildTests=OFF
cmake --install json-build --prefix "$PWD/json-sdk"
export CMAKE_PREFIX_PATH="$PWD/json-sdk"
```

### Clone and build

Use the same terminal on either platform. The recursive clone includes the versions of Rook and CastleVM that Castrel uses.

```sh
git clone --recurse-submodules https://github.com/Fanorisky/CastrelEngine.git
cd CastrelEngine
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++
cmake --build build -j 2
export PATH="$PWD/build:$PATH"
```

The last line puts Castrel's `rook` first in this terminal, even if you have standalone Rook installed. To keep it there in new terminals, add the full path to the build directory to your shell profile.

## Check the installation

This works without a display.

```sh
rook --version
```

## Update

Use Git to update a source build. The `rook upgrade` command is for published SDK releases.

```sh
git pull --ff-only
git submodule update --init --recursive
cmake --build build -j 2
```

Rebuild your games from source to pick up compiler changes.

## Install to a fixed directory

To keep the SDK apart from the source tree, install it with a prefix and use its `bin` directory. Repeat the install after rebuilding.

```sh
cmake --install build --prefix "$HOME/castrel"
export PATH="$HOME/castrel/bin:$PATH"
```

See the [SDK guide](/reference/sdk) for the directory layout.

## Native games

`rook bundle demo -o dist/demo` builds an executable with the game's assets. Keep the compiler and development libraries from the source build installed. On Windows, run it in the UCRT64 terminal.

## Tools for other platforms

The desktop build needs a separate runtime for [web builds](/guide/web) and [Android builds](/guide/android). Follow the instructions for your target, then check what Castrel can find.

```sh
rook doctor web
rook doctor android
```
