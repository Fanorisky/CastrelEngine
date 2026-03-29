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
