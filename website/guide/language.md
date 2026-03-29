# Rook for game code

This is the part of Rook that you meet in almost every game. The [Rook documentation](https://fanorisky.github.io/RookLang/) covers the whole language.

## Values and functions

```rook
fn damage(power: Int, armor: Int) -> Int {
    return int(max(1, power - armor))
}

fn main() {
    let name = "Rani"
    var health: Int = 20
    health -= damage(7, 3)
    print("${name} has ${health} health")
}
```

- `let` cannot be reassigned, `var` can. The type follows from the value, or you write it after a colon.
- The basic types are `Int`, `Float`, `Bool` and `String`. An `Int` becomes a `Float` where one is needed. Use `int(x)` to go back, which drops the fraction.
- `Int / Int` is a whole number. Write `320.0` instead of `320` when you want a fraction.
- `"${...}"` puts a value into text.
- Conditions must be `Bool`. There is no null value.

## Arrays and loops

```rook
fn main() {
    let scores: [Int] = []
    for i in 0..5 { scores.push(i * i) }
    scores.remove(0)
    for score in scores {
        if score > 10 { break }
        print(score)
    }
    assert(scores.length == 4, "four left")
}
```

`0..5` counts from 0 to 4. `push` adds to the end, `pop` takes the last item, `remove(i)` deletes by position and `clear` empties the array.

## Classes

```rook
class Enemy {
    var x: Float
    var health: Int = 3
    fn hit() { this.health -= 1 }
    fn speed() -> Float { return 40 }
}

class Bat extends Enemy {
    override fn speed() -> Float { return 90 }
}

fn main() {
    let enemies: [Enemy] = [Enemy(10), Bat(50, 1)]
    for enemy in enemies { enemy.x += enemy.speed() * 0.5 }
    enemies[1].hit()
    assert(enemies[1].health == 0 && enemies[1].x == 95, "the bat")
}
```

Without a `constructor`, the arguments fill the fields in order. Fields with a default can be left out from the end. Always write `this.` to reach a field or method.

Objects and arrays are shared. After `let b = a`, both names mean the same object.

## Choices with enums

```rook
enum Item { Coin(value: Int), Key, Potion(heal: Int) }

fn describe(item: Item) -> String {
    return match item {
        Coin(value) => "a coin worth ${value}"
        Key => "a key"
        Potion(heal) if heal > 10 => "a strong potion"
        Potion(_) => "a potion"
    }
}

fn main() {
    for item in [Coin(5), Key, Potion(20)] { print(describe(item)) }
}
```

The compiler reports a `match` that misses a case. A `match` can also pick a value from a `Bool`, as in `match alive { true => 0xffffff, false => 0x666666 }`.

## Functions as values

Buttons, signals and timers take a function to call later. The function can use variables around it.

```rook
import game.events as events

fn main() {
    let coins = events.Signal<Int>()
    var total = 0
    coins.connect(fn(amount: Int) { total += amount })
    coins.emit(3)
    coins.emit(4)
    assert(total == 7, "sum")
}
```

## Loading assets into fields

Every field needs a type and either a default or a constructor argument. Assets can only be loaded after the window opens, so give the field a harmless start value and fill it in `init`. An image handle can start at `0`. For a type without a useful empty value, use an array. The images here are [example files](/guide/assets#files-for-the-examples).

```rook
import game
import game.tiles as tiles

class Level extends App {
    var hero: Int = 0
    var ground: [tiles.TileLayer] = []

    override fn init() {
        this.hero = texture("sprites.png")
        this.ground = [tiles.TileLayer(tiles.TileSet(texture("tiles.png"), 16, 16), 20, 12)]
    }

    override fn draw() {
        clear(0x171633)
        this.ground[0].draw(Box(0, 0, 320, 180))
        blit(this.hero, 0, 0, 24, 24, 148, 80, 1, false)
    }
}

fn main() { run(Level(), 320, 180, "Level", 3) }
```
