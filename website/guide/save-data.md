# Save data

`game.save` stores named values in small JSON files that belong to the player. It works the same on desktop, Android and in the browser.

<LiveSample id="save-data" />

## Settings and records

`Preferences` is one file per game. It loads itself when you create it.

```rook
import game
import game.save as save

class Game extends App {
    var prefs: [save.Preferences] = []
    var score: Int = 0

    override fn init() { this.prefs = [save.Preferences("my-game")] }

    fn best() -> Int { return this.prefs[0].getInt("best", 0) }

    override fn update(dt: Float) {
        if pressed("space") { this.score += 1 }
        if this.score > this.best() {
            this.prefs[0].setInt("best", this.score)
            this.prefs[0].save()
        }
    }

    override fn draw() {
        clear(0x171633)
        text("SCORE ${this.score}   BEST ${this.best()}", 10, 10, 0xffffff, 1)
    }
}

fn main() { run(Game(), 320, 180, "Best score", 3) }
```

The second argument of a getter is returned when nothing was saved yet, or when the value has another type. New versions of a game can therefore read old saves. `save()` returns `false` when the file cannot be written, for example on a full disk.

## Save slots

Use `SaveData` with a slot name when the player can keep several games. Nothing is read until you call `load`.

Create `SaveData` and `Preferences` in `init()` or later, because they need the window to be open.

```rook
import game.save as save

fn main() {
    window(320, 180, "Save", 3)
    let slot = save.SaveData("lantern", "slot1")
    slot.setString("name", "Rani")
    slot.setInt("level", 4)
    slot.setFloat("time", 132.5)
    slot.setBool("lamp", true)
    assert(slot.save(), "written")

    let again = save.SaveData("lantern", "slot1")
    if again.load() {
        print("${again.getString("name", "Nobody")} is on level ${again.getInt("level", 1)}")
    } else {
        print("Empty slot")
    }
    slot.close()
    again.close()
}
```

| Method | Effect |
| --- | --- |
| `load()` | Read the file. Returns `false` if it is missing or damaged, and keeps the current values. A damaged file is copied to `name.json.damaged` |
| `save()` | Write the file. Returns `false` on failure |
| `setInt`, `setFloat`, `setBool`, `setString` | Store a value under a name |
| `getInt`, `getFloat`, `getBool`, `getString` | Read a value, with a fallback |
| `has(key)`, `remove(key)` | Check for a value or delete it |
| `close()` | Release the object. The file stays |

Game and slot names may contain letters, digits, `_` and `-`. Key names cannot start with `/`.

## Lists of things

Keys are plain text, so number them to store a list.

```rook
import game.save as save

fn main() {
    window(320, 180, "Save", 3)
    let slot = save.SaveData("garden", "trees")
    let trees = [12, 40, 77]
    slot.setInt("count", trees.length)
    for i in 0..trees.length { slot.setInt("tree${i}", trees[i]) }

    assert(slot.save(), "written")

    let again = save.SaveData("garden", "trees")
    assert(again.load(), "read")
    let loaded: [Int] = []
    for i in 0..again.getInt("count", 0) { loaded.push(again.getInt("tree${i}", 0)) }
    assert(loaded.length == 3 && loaded[2] == 77, "same trees")
}
```

## Where files go

| Platform | Folder |
| --- | --- |
| Linux | `~/.local/share/Castrel/NAME/` |
| Windows | `%APPDATA%\Castrel\NAME\` |
| Android | The app's private storage |
| Browser | The browser's storage (IndexedDB) for the page address. If the browser has none, data lasts until the page closes |

`save.directory("NAME")` returns this folder, for example to store a screenshot. Saving replaces the old file in one step, so a crash during a save does not leave half a file.

Call `save()` at natural moments such as the end of a level or when a setting changes. Calling it every frame wears on phones and slows the game. A phone may close the game at any time, so also save in [`pause`](/guide/game-loop#when-each-method-runs).
