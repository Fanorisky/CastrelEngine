# Data tables

Keep items, enemies, levels and prices in JSON files, and read them as structs. Rook checks the files while it compiles, so a wrong value never reaches a player.

## Describe a row

Every row is a struct with an `id`. Fields with an initial value can be left out of the file.

```json [items.json]
[
  { "id": "sword", "price": 40, "effect": { "Poison": { "time": 3, "power": 2 } } },
  { "id": "shield", "price": 25, "upgrade": "sword" },
  { "id": "apple" }
]
```

```rook
import core
import game
import game.tables as tables

enum Effect { Plain, Poison(time: Float, power: Int) }

struct Item {
    var id: String
    var price: Int = 10
    var effect: Effect = Effect.Plain
    var upgrade: core.Option<tables.Ref<Item>>
}

class Shop extends App {
    var items: tables.Table<Item> = tables.load<Item>("items.json")

    override fn draw() {
        clear(0x171633)
        var y = 10
        for item in this.items.all() {
            text("${item.id}  ${item.price}", 10, y, 0xffffff, 1)
            y += 12
        }
    }
}

fn main() { run(Shop(), 320, 180, "Shop", 3) }
```

The file `items.json` belongs in `assets`. The game reads it when it first uses the table.

| In the struct | In the file |
| --- | --- |
| `Int`, `Float`, `Bool`, `String` | `3`, `0.5`, `true`, `"text"` |
| A variant without values | `"Plain"` |
| A variant with values | `{ "Poison": { "time": 3, "power": 2 } }` |
| `tables.Ref<Item>` | The id of an item, such as `"sword"` |
| `core.Option<T>` | A value, `null`, or nothing |
| Arrays and tuples | `[1, 2, 3]` |
| `collections.Map<String, T>` | An object with any names |
| Another struct | An object with its fields |

## Read rows

| Method | Result |
| --- | --- |
| `get(id)` | The row. The game stops with a message if it does not exist |
| `find(id)` | `Some(row)` or `None` |
| `has(id)` | Whether the row exists |
| `at(ref)` | The row that a `Ref` names |
| `all()`, `ids()` | All rows or ids, in the order of the file |
| `size()` | The number of rows |

A row is a copy, so a new price on it does not change the table. Lists and objects inside of the row are shared with the table. Copy them before you change them.

`Ref<Item>` and `Ref<Monster>` are different types, so the compiler rejects a monster's id where an item belongs.

## Mistakes in the file

`rook check` names the line in the JSON file, and so do `build`, `bundle` and `test`:

```text
assets/items.json:14:18: error: $[2].upgrade: no Item has the id "gretsword". Did you mean "greatsword"?
```

It reports values of the wrong type, missing and unknown fields, ids that are empty or used twice, and references to rows that no table of that type has. `rook run` prints the same as warnings and starts anyway.

A field whose name starts with `_` is a note and is ignored, such as `"_note": "too strong?"`. Files whose name the game puts together while it runs are not checked. A wrong value there stops the game when it first uses the table.

The check computes initial values of fields too. They cannot use random numbers, files or the engine.

## Change values while the game runs

Start the game with `rook run --watch` and save the JSON file. The next `get` returns the new values. If the file has a mistake, the game keeps the old rows and the terminal says why.

Values that the game copied earlier stay as they are. `revision()` returns another number after each change, for games that need to update them.

## Edit the data in CastleDB

[CastleDB](http://castledb.org) is a free editor for tables with colors, references, lists inside of rows and much more. The `cdb` package reads its files, and you write no struct at all:

```sh
rook add registry:cdb@1.0.0
```

```rook ignore
// src/data.rook
import cdb

@generate cdb.types("bestiary.cdb")
```

Rook reads the file while it compiles and declares a struct for each sheet, an enum for each list of choices and a constant for each ID. Print the result with `rook expand`.

```rook ignore
// src/main.rook
import core
import data
import game
import game.assets as assets

class Guide extends App {
    var file: assets.TextFile = assets.textFile("bestiary.cdb")

    override fn init() {
        let book = core.expect(load(this.file.read()))
        let creature = book.creatures.get(creaturesMossling)
        print("${creature.name} lives in the ${book.habitats.get(creature.habitat).name}")
    }
}
```

| In the editor | In Rook |
| --- | --- |
| A sheet `creatures` | `struct Creatures`, and `creatures` in the `Database` |
| An ID `old_eye` in it | `const creaturesOldEye = "old_eye"` |
| Choices, flags, own types | An enum, a struct of `Bool` fields, an enum with values |
| A reference | The ID, for `get` of the other sheet |
| A list or a group of columns | An array of structs, or a struct |
| An optional column | `core.Option` |

A sheet with IDs has `get`, `find`, `has`, `all` and `size`. A mistake in the file stops the compiler and names its line. A few kinds of columns, such as pictures inside of the file, have no counterpart. Name them to leave them out: `cdb.types("bestiary.cdb", "creatures.picture")`.

With `rook run --watch`, `file.revision()` changes when you save in the editor. Call `load` again then. It returns an error for a broken file, so the game can keep the old data. The [Bestiary example](/guide/example-games#bestiary) does this.

Use `game.tables` for a few tables that you write by hand, and CastleDB when several people fill in a lot of data.
