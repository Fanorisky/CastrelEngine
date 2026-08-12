# Packages

A package is Rook code that several projects can share. Add one with a command and import it like your own files.

```sh
rook search score
rook add registry:scoreboard@1.0.0
```

```text
import scoreboard
import core

fn main() {
    let scores = scoreboard.Scores()
    scores.submit("Rani", 420)
    scores.submit("Bima", 380)
    print(core.valueOr(scores.best("Rani"), 0))
}
```

Some packages for games:

| Package | Use |
| --- | --- |
| [`tilemaps`](https://github.com/Fanorisky/rook-tilemaps) | Load maps from Tiled and LDtk |
| [`grid`](https://github.com/Fanorisky/rook-grid) | Pathfinding, flow fields and line of sight |
| [`netplay`](https://github.com/Fanorisky/rook-netplay) | Multiplayer rooms with a Rook server |
| [`sync`](https://github.com/Fanorisky/RookLang/tree/main/examples/sync) | [Send only the changes](/guide/multiplayer#send-only-what-changed) of a struct |
| [`cdb`](https://github.com/Fanorisky/RookLang/tree/main/examples/cdb) | Read files of the [CastleDB editor](/guide/tables#edit-the-data-in-castledb) as structs |
| [`panels`](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/panels) | [Interfaces from files](/guide/ui-files) with style sheets and hot reload |
| [`geometry`](https://github.com/Fanorisky/RookLang/tree/main/examples/geometry) | Noise, triangles, cells and polygons |
| [`locale`](https://github.com/Fanorisky/rook-locale) | Several languages, with plural forms |

`rook.json` now lists the package, and `rook.lock` records the exact version. Commit both files.

## Where packages come from

| Source | Command |
| --- | --- |
| The registry | `rook add registry:NAME@VERSION` |
| GitHub | `rook add OWNER/REPOSITORY` |
| A folder on your computer | `rook add ../my_library` |

Browse the [package list](https://fanorisky.github.io/RookLang/packages.html) from the Rook website. A copy of it comes with the SDK, so `--offline` works for the packages listed there.

## Commands

| Command | Effect |
| --- | --- |
| `rook list` | Show direct dependencies |
| `rook tree` | Show all of them |
| `rook update` | Move to newer allowed versions |
| `rook remove NAME` | Remove one |
| `rook install --frozen` | Fetch exactly what `rook.lock` says, for build servers |

`--as NAME` changes the import name when two packages would collide.

## Share your own code

```sh
rook new effects --lib
```

This creates a library with `src/lib.rook`. Another project uses it with `rook add ../effects`. Push it to GitHub to share it with everyone. Packages with C or C++ code are called [plugins](/guide/plugins).

A library can also write code for its users while their game compiles, as `sync` and `cdb` do. The Rook guide to [generated code](https://fanorisky.github.io/RookLang/documentation/generators.html) shows how.
