# The game loop

`App` runs your game. It calls your methods at fixed moments, from opening the window to closing it.

```rook
import game

class Game extends App {
    var ball: Vec2 = Vec2(40, 90)
    var speed: Vec2 = Vec2(120, 80)

    override fn init() { print("the window is open") }

    override fn update(dt: Float) {
        this.ball = this.ball + this.speed * dt
        if this.ball.x < 8 || this.ball.x > 312 { this.speed.x = -this.speed.x }
        if this.ball.y < 8 || this.ball.y > 172 { this.speed.y = -this.speed.y }
    }

    override fn draw() {
        clear(0x171633)
        circle(this.ball.x, this.ball.y, 8, 0xffc766)
    }

    override fn shutdown() { print("goodbye") }
}

fn main() { run(Game(), 320, 180, "Loop", 3) }
```

## When each method runs

| Method | Called |
| --- | --- |
| `init()` | Once, after the window opens. Load assets here |
| `resize(width, height)` | Before the first update and whenever the window size changes |
| `update(dt)` | Once per simulation step |
| `draw()` | Once per frame, after the updates |
| `pause()`, `resume()` | When the game stops and continues, for example as the window loses focus |
| `shutdown()` | Once, when the loop ends |
| `dispose()` | Last. Release what you own |

The default versions pass each call on to the current [scene](/guide/scenes). If you override one of them in an app with scenes, call `super.update(dt)` and so on to keep that behavior.

::: warning
`Demo()` in `run(Demo(), ...)` is created before the window opens. Loading an asset in a field's default value stops the game with `call window() before using the game API`. Load it in `init`.
:::

## Fixed steps

The simulation always advances in equal steps, 1/60 second unless you change `fixedHz` in [`GameConfig`](/api/). A fast display may draw several frames for the same step, and a slow frame is followed by several steps to catch up. Game rules therefore behave the same on every computer.

After a long stall the loop catches up by at most eight steps and drops the rest. The game then runs slower for a moment and does not jump.

- Put movement, timers and rules in `update`. Put only drawing in `draw`.
- `delta()` returns the step length anywhere in the code. `frame()` counts drawn frames.
- [Key presses](/guide/keyboard-mouse) are reported to exactly one step, even if a frame runs several.

## Configure the window and loop

`run` covers the common case. Use `runWithConfig` for the rest.

```rook
import game

class Game extends App {
    override fn draw() { clear(0x20335a) }
}

fn main() {
    let config = GameConfig(384, 216, "Lantern", 3)
    config.resizable = true
    config.vsync = true
    config.quitOnEscape = false
    runWithConfig(Game(), config)
}
```

| Field | Default | Meaning |
| --- | --- | --- |
| `width`, `height` | 640, 360 | Canvas size in game pixels |
| `title` | `"Castrel"` | Window title |
| `scale` | 1 | First window size as a multiple of the canvas, 1 to 16 |
| `fullscreen` | `false` | Start in fullscreen |
| `resizable` | `false` | Let the player resize the window |
| `vsync` | `true` | Request presentation on the display’s refresh. Check `display.vsync()` after opening the window |
| `targetFPS` | 60 | Upper limit for drawn frames. 0 removes the limit |
| `fixedHz` | 60 | Simulation steps per second, 1 to 1000 |
| `pauseOnBlur` | `true` | Pause the game and all sound while another window has the focus. An editor that debugs the game turns this off |
| `quitOnEscape` | `true` | Close the game with Esc |
| `gcBudgetMicros` | 250 | Microseconds for incremental heap sweeping per frame, checked between blocks. Set to 0 to disable slices. Full collection can still pause the game |
| `skipHiddenDraws` | `false` | Skip both drawing callbacks while an editor has stopped requesting pictures. Updates continue |

The frame cap still applies if the driver refuses VSync. Setting `vsync` to `false` allows unsynchronized swaps, which can cause tearing. A custom loop using `window()` can call `display.setVsync(false)` from `game.display` to opt out.

Only turn on `skipHiddenDraws` if the simulation can run without calling `draw` or `drawUI`.

An open [dialog or dropdown](/guide/ui-controls#dialogs) uses Esc first, and the game stays open. Set `quitOnEscape` to `false` when Esc opens a menu, and call `quit()` yourself. To use a single press for something else, call `input.claim("escape")` in `update`.

## Pausing

Set `this.paused = true` in the app to stop updates. Drawing continues. Because `update` no longer runs, nothing in it can unpause the game. For a pause menu, push a [scene](/guide/scenes#a-stack-of-scenes) instead.

Music keeps playing while the app is paused this way.

## Write your own loop

You can leave out `App`. Open the window once, check `running()` and end each frame with `present()`. Every pass is then one step and one frame.

```rook
import game

fn main() {
    window(320, 180, "Plain loop", 3)
    var x = 0.0
    while running() {
        if pressed("escape") { quit() }
        x = (x + 60 * delta())
        if x > 320 { x = 0 }
        clear(0x171633)
        circle(x, 90, 6, 0x6fe0c0)
        present()
    }
}
```

This suits small tools and experiments. The fixed-step catch-up and lifecycle calls belong to `App`.
