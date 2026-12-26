# Desktop builds

`rook bundle` compiles a game to a native program for the system you are on and puts its assets next to it in one file.

```sh
rook bundle demo -o dist/demo
```

```text
dist/demo/
  demo          the program, demo.exe on Windows
  lib/          libraries it needs, on Linux
  game.pak      your assets in one file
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

## The asset file

`game.pak` holds everything from `assets`. Shaders are compiled and checked on the way in, files with the same content are stored once, and damaged files are noticed. Music still plays without loading into memory first.

It is not encrypted. Anyone who wants your pictures can take them out.

Add `--loose` to get the `assets` folder instead. You need it if the game opens its assets with `fs.readText`, which only sees real files. `assets.readText("notes.txt")` reads both.

A folder named `assets` beside the program lies on top of `game.pak`. Put a changed picture there to try it without a new build.

### Send only what changed

Keep the output of every version you publish. For the next one, name its `game.pak`:

```sh
rook bundle demo -o dist/update --patch dist/demo/game.pak
```

The new folder holds the program and `game1.pak`, with only the assets that are new, changed or removed. Players copy it over their game. If `game1.pak` already lies beside the old file, the next patch is `game2.pak`, and so on.

## Libraries

The bundle holds the shared libraries that players may not have, in `lib` on Linux and next to the program on Windows. Graphics drivers, sound servers, fonts and the C and C++ libraries come from the player's system.

Build on the oldest Linux version you want to support. A program built on a newer one may not start there.

Always try the result on a computer that has never had Castrel installed.

## Bytecode

`rook build demo` writes `demo/out/demo.rbc`, a small file that runs anywhere with the matching SDK.

```sh
castlevm demo/out/demo.rbc --assets demo/assets
```

## Licenses

Castrel uses the MIT license, and the libraries above have their own. Ship their notices with your game. The [list of notices](https://github.com/Fanorisky/CastrelEngine/blob/main/THIRD_PARTY_NOTICES.md) names them all.
