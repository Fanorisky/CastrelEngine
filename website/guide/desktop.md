# Desktop builds

`rook bundle` compiles a game to a native program for the system you are on and puts its assets next to it.

```sh
rook bundle demo -o dist/demo
```

```text
dist/demo/
  demo          the program, demo.exe on Windows
  assets/       your files
```

Start `dist/demo/demo` to play. It accepts the same [options](/guide/project#options-for-running) as `rook run`. The output folder must be new or empty.

You need a C and C++ compiler, the same as for [building Castrel](/guide/installation). Players do not need one.

## Faster builds

| Option | Effect |
| --- | --- |
| `-O3` | Stronger optimization |
| `--lto` | Optimize across all parts of the program |
| `--cpu-native` | Use every feature of your own processor. The game may crash on others, so do not publish it |

```sh
rook bundle demo -O3 --lto -o dist/demo
```

Bigger numbers are not always faster. [Measure](/guide/performance) with a replay.

## Libraries

The program uses shared libraries for windows, images, fonts and sound. Players need them too.

| System | What to do |
| --- | --- |
| Linux | Name the packages: SDL3, libpng, libjpeg, FreeType, libsndfile and OpenGL. `ldd dist/demo/demo` lists every file |
| Windows | Copy the needed DLL files from the MSYS2 `mingw64/bin` folder next to the program. `ldd dist/demo/demo.exe` lists them |

Build on the oldest Linux version you want to support. A program built on a newer one may not start there.

Always try the result on a computer that has never had Castrel installed.

## Bytecode

`rook build demo` writes `demo/out/demo.rbc`, a small file that runs anywhere with the matching SDK.

```sh
castlevm demo/out/demo.rbc --assets demo/assets
```

## Licenses

Castrel uses the MIT license, and the libraries above have their own. Ship their notices with your game. The [list of notices](https://github.com/Fanorisky/CastrelEngine/blob/main/THIRD_PARTY_NOTICES.md) names them all.
