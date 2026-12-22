# Source and lifecycle

Import `game` to use the base application class. Override the lifecycle methods needed by your game.

```rook
import game

class Demo extends App {
    override fn update(dt: Float) {
        // Advance simulation here
    }

    override fn draw() {
        clear(0x161328)
    }
}

fn main() {
    run(Demo(), 320, 180, "Demo", 3)
}
```

The default app delegates update and drawing to its active scene. Load assets in `init()` or after the window opens. See [the engine guide](/reference/engine-guide#lifecycle-and-simulation) for scene transitions and lifecycle callbacks.

[Read the implementation](https://github.com/Fanorisky/CastrelEngine/blob/main/lib/game.rook).
