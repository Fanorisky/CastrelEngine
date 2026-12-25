# Installation

One command installs Castrel with `rook`, which creates, checks, runs and packages games, and `castlevm`, which runs compiled bytecode. It includes everything for browser games.

## Linux

Castrel runs on x86_64 with Ubuntu 24.04, Debian 13 or a newer system. Install the libraries that games need, then Castrel itself. It goes into `~/.castrel` without root.

```sh
sudo apt install curl libgl1 libegl1 libpng16-16t64 libfreetype6 libsndfile1
curl -fsSL https://fanorisky.github.io/CastrelEngine/install.sh | sh
```

Open a new terminal when it is done.

## Windows

Run this in PowerShell on 64-bit Windows 10 or newer. It needs no administrator rights and contains every library.

```powershell
irm https://fanorisky.github.io/CastrelEngine/install.ps1 | iex
```

## Check the installation

```sh
rook --version
rook new demo --game
rook run demo
```

A window opens with a square that you can move with **Left** and **Right**. Press **Esc** to leave. On a machine without a display, run a [recorded game](/guide/testing#replays) instead.

## Update

```sh
rook upgrade
rook upgrade --check
rook upgrade --version 2.0.0
```

The first command installs the newest release, the second one only looks for it, and the third one selects a version. The version before stays on disk. Once a day, `rook` looks for a new version and mentions it, but never installs it. `rook upgrade --notify off` stops that.

Castrel contains [Rook](https://fanorisky.github.io/RookLang/), so you do not need both. If you have both, the first one in your path is used.

## Tools for other platforms

`rook doctor` lists what each platform needs and what is missing.

```sh
rook doctor
rook doctor android
rook doctor web
```

[Web](/guide/web) builds work at once. [Android](/guide/android) builds also need the Android tools and a runtime that you build once. A Castrel built from source needs a web runtime too. Those pages explain how.

## Native games

`rook bundle` turns a game into an executable, which needs a C and C++ compiler. On Debian or Ubuntu, install it with the development libraries.

```sh
sudo apt install build-essential libgl-dev libpng-dev libfreetype-dev libsndfile1-dev
```

On Windows, install the packages from the next section and run `rook bundle` in the MSYS2 MINGW64 terminal.

## Build from source

### Linux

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

### Windows

Use [MSYS2](https://www.msys2.org/) and its MINGW64 terminal. Install the packages listed under [Windows](https://github.com/Fanorisky/CastrelEngine/blob/main/README.md#windows) in the README, clone the repository as above, and select GCC when configuring.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++
cmake --build build -j 2
export PATH="$PWD/build:$PATH"
```

### Update the sources

```sh
git pull
git submodule update --init --recursive
cmake --build build -j 2
```

Rebuild your games after an update. Bytecode from an older version still runs, but only new builds get compiler changes.

### Install to a fixed directory

To keep the SDK apart from the source tree, install it with a prefix and use its `bin` directory.

```sh
cmake --install build --prefix "$HOME/castrel"
export PATH="$HOME/castrel/bin:$PATH"
```

The directory can be moved as a whole. See the [SDK guide](/reference/sdk) for its contents.
