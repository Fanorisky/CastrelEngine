# Math and random numbers

Basic functions such as `sin`, `sqrt`, `min`, `max`, `clamp`, `floor` and `abs` are always available. `game.math` adds helpers for games.

## Vectors

`Vec2` holds an x and a y. It supports `+`, `-`, `*` and `/` by a number, and `==`.

```rook
import game

fn main() {
    let player = Vec2(100, 80)
    let enemy = Vec2(40, 0)
    let toPlayer = player - enemy
    assert(toPlayer.length() == 100, "distance")
    let step = enemy + toPlayer.unit() * 10
    assert(abs(step.x - 46) < 0.001 && abs(step.y - 8) < 0.001, "ten pixels closer")
}
```

`unit()` returns the same direction with length 1, or (0, 0) for a zero vector. Vectors are objects. After `let b = a`, changing `b.x` changes `a.x`. Create a new `Vec2` to copy one.

## Between two values

```rook
import game.math as math

fn main() {
    assert(math.lerp(10, 20, 0.5) == 15, "halfway")
    assert(math.inverseLerp(10, 20, 15) == 0.5, "how far")
    assert(math.remap(5, 0, 10, 100, 200) == 150, "from one range to another")
    assert(math.moveTowards(0, 100, 30) == 30, "at most 30")
    assert(math.moveTowards(90, 100, 30) == 100, "without overshoot")
}
```

| Function | Result |
| --- | --- |
| `lerp(a, b, t)` | The value between `a` and `b` at `t` from 0 to 1 |
| `inverseLerp(a, b, v)` | Where `v` lies between `a` and `b` |
| `remap(v, a, b, c, d)` | Convert `v` from the range a to b into c to d |
| `smoothstep(a, b, v)` | 0 to 1 with a soft start and end |
| `moveTowards(v, target, distance)` | Step towards a number without passing it |
| `approach(v, target, distance)` | The same for a `Vec2` |

For steady movement, use `moveTowards(x, target, speed * dt)`. For a movement that slows down as it arrives, use `lerp(x, target, min(1, 5 * dt))`.

## Angles

Angles are in radians. `math.PI` is half a turn and `math.TAU` a full one. On screen, 0 points right and positive angles turn clockwise.

```rook
import game
import game.math as math

class Turret extends App {
    var angle: Float = 0

    override fn update(dt: Float) {
        let aim = atan2(mouseY() - 90, mouseX() - 160)
        this.angle = math.rotateTowards(this.angle, aim, 2 * dt)
    }

    override fn draw() {
        clear(0x171633)
        circle(160, 90, 12, 0x8d6bff)
        line(160, 90, 160 + cos(this.angle) * 30, 90 + sin(this.angle) * 30, 0xffffff)
    }
}

fn main() { run(Turret(), 320, 180, "Turret", 3) }
```

`rotateTowards` and `lerpAngle` take the short way around. `wrapAngle` brings an angle into the range from minus PI to PI. `radians` and `degrees` convert.

## Random numbers

`random()` returns a number from 0 up to 1. `seed(n)` makes the following numbers repeatable.

For levels, use a `RandomStream`. It has its own state, so the same seed always builds the same level, no matter what else uses random numbers.

<LiveSample id="cave" />

```rook
import game.math as math

fn main() {
    let first = math.RandomStream(42)
    let second = math.RandomStream(42)
    for i in 0..5 { assert(first.nextInt(6) == second.nextInt(6), "same dice") }
    let chance = first.nextFloat()
    if chance < 0.25 { print("a rare find") }
}
```

`nextInt(n)` returns 0 up to n minus 1. `nextFloat()` returns 0 up to 1. These streams are meant for games and must not be used for passwords or other secrets.
