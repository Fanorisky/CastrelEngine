# Plugins

A plugin is a package with C or C++ code inside. Use one for a physics engine, a database or a library that already exists.

::: warning
Plugins run with all rights of your user account. Look at the source before you allow one. Rook refuses to build or load plugins until you add `--trust-plugins`.
:::

## Add physics with Box2D

Plugins need a C17 and C++20 compiler, CMake and Ninja.

```sh
rook new marbles --game
cd marbles
rook add registry:box2d@1.0.0
```

Replace `src/main.rook` with this program.

```text
import game
import box2d as physics

class Marbles extends App {
    var world: Handle<box2d.World> = physics.world(0, 20)
    var balls: [Handle<box2d.Body>] = []

    override fn init() {
        let floor = physics.body(this.world, 8, 8.5, false)
        physics.box(floor, 8, 0.5, 0, 0.3)
    }

    override fn update(dt: Float) {
        if pressed("pointer") {
            let ball = physics.body(this.world, mouseX() / 20.0, mouseY() / 20.0, true)
            physics.circle(ball, 0.4, 1, 0.5)
            this.balls.push(ball)
        }
        physics.step(this.world, dt, 4)
    }

    override fn draw() {
        clear(0x171633)
        rect(0, 160, 320, 20, 0x4c5a96)
        for ball in this.balls {
            circle(physics.x(ball) * 20, physics.y(ball) * 20, 8, 0xffc766)
        }
    }
}

fn main() { run(Marbles(), 320, 180, "Marbles", 3) }
```

```sh
rook run --trust-plugins
```

Box2D works in meters, so the game divides and multiplies by 20 pixels per meter. Call `step` once in each `update`.

## Available plugins

| Name | Purpose |
| --- | --- |
| `box2d` | Rigid bodies, circles, boxes and collisions |
| `sqlite` | An SQL database in a file or in memory |
| `mathx` | A tiny example to learn from |

[Pinfall](/guide/example-games#pinfall) uses all three in one game.

## Publish a game with plugins

- **Desktop:** `rook bundle --trust-plugins -o dist/marbles`
- **Android:** `rook build --target android --trust-plugins`, with the [NDK](/guide/android#machine-code-and-plugins) installed. Java and Kotlin libraries need a [bridge](/guide/android-java) and no plugin.
- **Web:** Use the build script of the source checkout, because Emscripten must compile the plugin. Set `CASTREL_TRUST_PLUGINS=1` and see the [plugin notes](https://github.com/Fanorisky/CastrelEngine/blob/main/docs/plugins.md#deployment).

## Write your own

`rook new sample --plugin` creates a complete example. The [Rook plugin guide](https://github.com/Fanorisky/RookLang/blob/main/docs/plugins.md) explains the C interface, supported types and versioning.
