# Window and display

A game draws on a canvas of a fixed size, and Castrel scales it to the window. You can lay out the game in canvas pixels and ignore the real screen size.

## Choose a scale mode

Call `scaleMode` in `init` to decide what happens when the window and the canvas have different shapes.

```rook
import game
import game.graphics as graphics

class Game extends App {
    override fn init() { graphics.scaleMode("expand") }

    override fn draw() {
        clear(0x2b2352)
        text("LIVES 3", 8, 8, 0xffffff, 1)
        text("SCORE 0", canvasWidth() - 50, 8, 0xffffff, 1)
        rect(0, canvasHeight() - 20, canvasWidth(), 20, 0x4bd0a0)
    }
}

fn main() {
    let config = GameConfig(320, 180, "Scaling", 3)
    config.resizable = true
    runWithConfig(Game(), config)
}
```

| Mode | Result |
| --- | --- |
| `"fit"` | The default. As large as possible, with black bars |
| `"integer"` | Whole multiples only, so all pixels have the same size. Works like `"fit"` when the window is smaller than the canvas |
| `"stretch"` | Fills the window and distorts the picture |
| `"expand"` | Fills the window by making the canvas wider or taller, up to 4096 pixels per side |

`"expand"` suits phones, which come in many shapes. The size you asked for is then the minimum. Read `canvasWidth()` and `canvasHeight()` every frame and place the interface relative to the edges, as above.

## Fullscreen and size

```rook
import game
import game.display as display

class Game extends App {
    override fn update(dt: Float) {
        if pressed("f11") { display.toggleFullscreen() }
        if pressed("1") { display.setWindowSize(640, 360) }
        if pressed("2") { display.setWindowSize(1280, 720) }
        if pressed("v") { display.setVsync(!display.vsync()) }
    }

    override fn draw() {
        clear(0x171633)
        text("${display.windowWidth()} X ${display.windowHeight()}", 8, 8, 0xffffff, 1)
    }
}

fn main() { run(Game(), 320, 180, "Display", 3) }
```

`setFullscreen`, `setWindowSize` and `setVsync` return `false` when the system refuses. Android games are always fullscreen. In a browser the page sets the size, and fullscreen only works right after a key press or click.

## Keep clear of the notch

`display.safeArea()` returns the part of the canvas that is not covered by a camera notch, rounded corners or system bars. Draw the background across the whole canvas, and place text and buttons inside the safe area.

```rook
import game
import game.display as display

class Hud extends App {
    override fn draw() {
        clear(0x171633)
        let safe = display.safeArea()
        text("SCORE 0", safe.x + 8, safe.y + 8, 0xffffff, 1)
        text("II", safe.x + safe.w - 20, safe.y + 8, 0xffffff, 1)
    }
}

fn main() { run(Hud(), 320, 180, "HUD", 3) }
```

## Take a screenshot

`display.screenshot(path)` saves the canvas as a PNG without bars. Call it at the end of `draw`. In `update` it would save the previous frame. It returns `false` if the file cannot be written.

```rook
import game
import game.display as display
import game.save as save

class Photo extends App {
    var wanted: Bool = false

    override fn update(dt: Float) { if pressed("f12") { this.wanted = true } }

    override fn draw() {
        clear(0x2b2352)
        circle(160, 90, 40, 0xffe2a8)
        if this.wanted {
            this.wanted = false
            display.screenshot(save.directory("photo") + "moon.png")
        }
    }
}

fn main() { run(Photo(), 320, 180, "Photo", 3) }
```

The [save folder](/guide/save-data#where-files-go) is a safe place on every platform. A browser downloads the picture instead.

## Limits

- Each canvas side is 1 to 4096 pixels, and the first window at most 8192.
- `mouseX()` and `mouseY()` are canvas coordinates. Over the black bars they lie outside the canvas.
- Headless runs have no window. Calls that change it return `false`, and screenshots still work.
