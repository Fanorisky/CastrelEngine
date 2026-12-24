# Installation

Castrel is built from source with CMake. The build produces `rook`, which creates, checks, runs and packages games, and `castlevm`, which runs compiled bytecode.

## Linux

On Debian 13 or Ubuntu 26.04, install the compiler and libraries.

```sh
sudo apt install build-essential cmake ninja-build python3 \
  libsdl3-dev libpng-dev libjpeg-dev libfreetype-dev libsndfile1-dev \
  libgl-dev libegl-dev nlohmann-json3-dev git
```

Older releases do not package SDL3. Build [SDL3](https://github.com/libsdl-org/SDL) yourself there and pass its install directory to CMake with `-DCMAKE_PREFIX_PATH`.

Clone the repository with its submodules and build it.

```sh
git clone --recurse-submodules https://github.com/Fanorisky/CastrelEngine.git
cd CastrelEngine
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 2
export PATH="$PWD/build:$PATH"
```

The last line lasts until you close the terminal. Add it to your shell profile with the full path to keep it.

## Windows

Use [MSYS2](https://www.msys2.org/) and its MINGW64 terminal. Install the packages listed under [Windows](https://github.com/Fanorisky/CastrelEngine/blob/main/README.md#windows) in the README, clone the repository as above, and select GCC when configuring.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++
cmake --build build -j 2
export PATH="$PWD/build:$PATH"
```

## Check the installation

```sh
rook --version
rook run examples/moonkeep
```

Moonkeep opens in a window. Press **Enter** to start and **Esc** to leave. On a machine without a display, run a [recorded game](/guide/testing#replays) instead.

## Tools for other platforms

`rook doctor` lists what each platform needs and what is missing.

```sh
rook doctor
rook doctor android
rook doctor web
```

[Android](/guide/android) and [web](/guide/web) builds also need a runtime that is built once and stored with the SDK. Those pages explain how.

## Update

```sh
git pull
git submodule update --init --recursive
cmake --build build -j 2
```

Rebuild your games after an update. Bytecode from an older version still runs, but only new builds get compiler changes.

## Install to a fixed directory

To keep the SDK apart from the source tree, install it with a prefix and use its `bin` directory.

```sh
cmake --install build --prefix "$HOME/castrel"
export PATH="$HOME/castrel/bin:$PATH"
```

The directory can be moved as a whole. See the [SDK guide](/reference/sdk) for its contents.
