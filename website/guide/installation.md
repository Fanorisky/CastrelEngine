# Installation

[Open the playground](/playground) to edit and run a game in your browser. You can also [play the examples](/showcase) without installing anything.

[Castrel 0.6.0](https://github.com/Fanorisky/CastrelEngine/releases/tag/v0.6.0) includes the Rook compiler, CastleVM, game libraries, examples and the web and Android runtimes. Install the SDK for [Linux](#linux) or [Windows](#windows), [download an archive](#downloads) or [build from source](#build-from-source).

## Linux

On x86_64 systems running Ubuntu 24.04, Debian 13 or newer, install the libraries and run the installer.

```sh
sudo apt install curl libgl1 libegl1 libpng16-16t64 libfreetype6 libsndfile1
curl -fsSL https://fanorisky.github.io/CastrelEngine/install.sh | sh
```

The installer checks the archive's SHA-256 checksum and installs Castrel in `~/.castrel`. Open a new terminal to [check the installation](#check-the-installation).

## Windows

On 64-bit Windows 10 or newer, open PowerShell and run the installer.

```powershell
irm https://fanorisky.github.io/CastrelEngine/install.ps1 | iex
```

It verifies the archive, installs Castrel in `$HOME\.castrel` and adds the tools to your user path. Open a new terminal to [check the installation](#check-the-installation).

## Downloads

| Castrel 0.6.0 | Archive | SHA-256 |
| --- | --- | --- |
| Linux x86_64 | [SDK tar.gz](https://github.com/Fanorisky/CastrelEngine/releases/download/v0.6.0/castrel-0.6.0-linux-x86_64.tar.gz) | [Linux checksums](https://github.com/Fanorisky/CastrelEngine/releases/download/v0.6.0/castrel-0.6.0-SHA256SUMS.txt) |
| Windows x86_64 | [SDK zip](https://github.com/Fanorisky/CastrelEngine/releases/download/v0.6.0/castrel-0.6.0-windows-x86_64.zip) | [Windows checksum](https://github.com/Fanorisky/CastrelEngine/releases/download/v0.6.0/castrel-0.6.0-windows-SHA256SUMS.txt) |
| Source with Rook and CastleVM | [Source tar.gz](https://github.com/Fanorisky/CastrelEngine/releases/download/v0.6.0/castrel-0.6.0-source.tar.gz) | [Source checksum](https://github.com/Fanorisky/CastrelEngine/releases/download/v0.6.0/castrel-0.6.0-SHA256SUMS.txt) |

For a manual installation, extract the SDK and add its `bin` directory to your path. Keep the other folders alongside it. The source archive includes both submodules. GitHub's automatic source archives omit them.

## Check the installation

Run these commands in a directory where you can create a new `demo` folder.

```sh
rook --version
rook new demo --game
rook test demo
rook run demo --watch
```

The version output should include `Castrel Engine 0.6.0`. If only Rook appears, put Castrel's `bin` directory first on your path. In the game, move the square with **Left** and **Right**. Edit `demo/src/main.rk` and save to see a change while the game runs. Press **Esc** to quit. On a machine without a display, use `rook run demo --headless --frames 60`.

## Update

Use `rook upgrade --check` to check for a newer SDK, `rook upgrade` to install it or `rook upgrade --version 0.6.0` to select this release. For a Git checkout, [update the sources](#update-the-sources).

## Tools for other platforms

The Linux and Windows SDKs include the runtimes for [web builds](/guide/web) and [Android builds](/guide/android). Web builds work immediately. Android also needs a JDK and the Android SDK. If you built Castrel from source, follow each platform guide to build the matching runtime first.

```sh
rook doctor web
rook doctor android
```

## Native games

`rook bundle demo -o dist/demo` builds an executable with the game's assets. On Debian or Ubuntu, install a C and C++ compiler and the development libraries first.

```sh
sudo apt install build-essential libgl-dev libpng-dev libfreetype-dev libsndfile1-dev
```

On Windows, install the [source build tools](#windows-source-build) and run `rook bundle` in the MSYS2 UCRT64 terminal.

## Build from source

### Linux source build

On Debian 13 or Ubuntu 26.04, install the compiler and libraries.

```sh
sudo apt install build-essential cmake ninja-build git pkg-config python3 \
  libsdl3-dev libpng-dev libjpeg-dev libfreetype-dev libsndfile1-dev \
  libgl-dev libegl-dev nlohmann-json3-dev
```

If your distribution lacks SDL3, [build SDL3](https://github.com/libsdl-org/SDL) and pass its install directory to CMake with `-DCMAKE_PREFIX_PATH`. Continue with [Clone and build](#clone-and-build).

### Windows source build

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

Use the same terminal on either platform. The recursive clone includes the versions of Rook and CastleVM that Castrel uses. If you extracted the [source archive](#downloads), open its directory and start at the first CMake command.

```sh
git clone --recurse-submodules https://github.com/Fanorisky/CastrelEngine.git
cd CastrelEngine
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++
cmake --build build -j 2
export PATH="$PWD/build:$PATH"
```

The last line puts Castrel's `rook` first in this terminal, even if you have standalone Rook installed. To keep it there in new terminals, add the full path to the build directory to your shell profile.

### Check the source build

From the CastrelEngine directory, render a picture of Chess. This works without a display.

```sh
rook --version
rook run examples/chess --headless --frames 4 --screenshot chess.png
```

`chess.png` should show the board. Run `rook run examples/chess` to play, or follow the [quick start](/guide/quick-start) to create your own game.

### Update the sources

Run these commands from a Git checkout.

```sh
git pull --ff-only
git submodule update --init --recursive
cmake --build build -j 2
```

Rebuild your games from source to pick up compiler changes.

### Install to a fixed directory

To keep the SDK apart from the source tree, install it with a prefix and use its `bin` directory. Repeat the install after rebuilding.

```sh
cmake --install build --prefix "$HOME/castrel"
export PATH="$HOME/castrel/bin:$PATH"
```

See the [SDK guide](/reference/sdk) for the directory layout.
