# Projects and commands

A game is a folder with a manifest, Rook source and asset files.

```text
demo/
  rook.json        name, entry file, dependencies, platform settings
  src/main.rk      the program, with fn main()
  assets/          images, sounds, fonts and models
  out/             build results, ignored by Git
```

`rook new demo --game` creates everything except `assets`, which you add when you need it. A single `.rk` file also runs without a manifest, for example `rook run ball.rk`.

Older games with `.rook` files still work. If you rename the entry file, update `entry` in `rook.json` too. Imports prefer `.rk` when both names exist in one folder.

## The manifest

```json
{
  "name": "demo",
  "version": "1.0.0",
  "entry": "src/main.rk",
  "dependencies": {},
  "platforms": {
    "android": { "label": "Demo", "icon": "icon.png" },
    "web": { "title": "Demo", "icon": "icon.png" }
  }
}
```

The icons are optional. If you name one, put that PNG in the project folder.

| Field | Meaning |
| --- | --- |
| `name` | Project name with letters, digits and underscores. It names the built files |
| `version` | Three numbers such as `1.2.0` |
| `entry` | The file with `fn main()` |
| `dependencies` | [Packages](/guide/packages), by import name |
| `platforms` | Settings for [Android](/guide/manifest#android) and the [web](/guide/manifest#web) |

## Split code into files

Put `player.rk` next to `main.rk` and import it by name. Its public classes and functions are then available directly.

```text
import game
import player
```

If a module starts with `namespace world.player`, import it with an alias, for example `import world.player as player`. All engine modules except `game` and `three` work this way.

## Commands

Commands take a file or a project folder, and use the current folder when you leave it out.

| Command | Result |
| --- | --- |
| `rook check demo` | Find errors without running |
| `rook run demo` | Compile and play |
| `rook run demo --watch` | Play and reload changed code and assets. With `--target android`, on a phone |
| `rook test demo` | Run the tests |
| `rook build demo` | Write bytecode to `demo/out/demo.rbc` |
| `rook bundle demo -o dist/demo` | Write a native program with its assets |
| `rook build demo --target web` | Write a browser build to `demo/out/web` |
| `rook build demo --target android` | Write an APK |

## Options for running

| Option | Effect |
| --- | --- |
| `--assets DIR` | Load assets from another folder |
| `--renderer auto`, `gl` or `software` | Choose the [renderer](/guide/performance#renderers) |
| `--render-stats` | Print the renderer and draw counts at exit |
| `--headless` | Run without a window or sound |
| `--frames N` | Stop after N frames |
| `--input FILE` | Play a [recorded input file](/guide/testing#replays) |
| `--screenshot FILE.png` | Save the last frame |
| `--profile` | Print time and instruction counts per function |
| `--limit N` | Stop after N instructions, to catch endless loops |

The same options work with `castlevm game.rbc` and with a bundled game. Words after `--` go to the game itself.
