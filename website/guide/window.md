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

## Sharp or pixelated

By default the game draws on the small canvas, which is then enlarged. Every pixel stays visible, which suits pixel art. Two settings change that. Both need a graphics card and do nothing with the software renderer.

```rook
import game
import game.graphics as gfx

class Round extends App {
    override fn init() {
        gfx.sharp()
        gfx.antialias()
    }

    override fn draw() {
        clear(0x171633)
        circle(160, 90, 60, 0xffc766)
        text("${gfx.sharpness()} PIXELS PER UNIT", 8, 8, 0xffffff, 1)
    }
}

fn main() { run(Round(), 320, 180, "Round", 3) }
```

| Function | Effect |
| --- | --- |
| `gfx.sharp(limit)` | Draws shapes, fonts and 3D with the pixels of the screen. The game keeps its canvas size and coordinates |
| `gfx.antialias(samples)` | Smooth edges from 2, 4 or 8 samples per pixel. 4 is the default and 1 turns them off |
| `gfx.sharpness()` | How many pixels of the screen one unit takes now |

`GameConfig` has the same settings as `sharpness` and `antialias`. Use [`uiSharpness`](/guide/ui#sharp-text-over-a-low-resolution-world) for text and controls that need more pixels than the world.

More pixels cost more time, above all with 3D or full-screen shaders on a phone. `gfx.sharp(2)` stops at two pixels per unit, and `gfx.sharp(1)` returns to the canvas. Images keep their own pixels, and [render targets](/guide/effects) keep the size you gave them. Screenshots have the size of the sharp picture.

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

Castrel requests VSync by default. Check `display.vsync()` after opening the window. A frame cap can still limit the rate if the driver refuses the request. See [tearing and uneven motion](/guide/frame-times#tearing-and-uneven-motion) for a display test.

## Keep clear of the notch

`display.safeArea()` returns the part of the canvas that is clear of the camera notch, and of the system bars outside fullscreen. Hidden bars take no room. Draw the background across the whole canvas, and place text and buttons inside the safe area.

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

## Make room for the keyboard

Android moves the whole picture up when the keyboard would cover a text field. A button below the field can still be covered. To place things yourself, turn this off with `display.keyboardPan(false)` and read `display.keyboardArea()` in every frame. Its height is 0 while the keyboard is closed.

```rook
import game
import game.display as display
import game.ui as ui

class Chat extends App {
    var root: ui.Root = ui.Root()
    var line: ui.TextInput = ui.TextInput(0, 0, 240, 24)
    var send: ui.Button = ui.Button("Send", 0, 0, 64, 24)

    override fn init() {
        display.keyboardPan(false)
        this.root.add(this.line)
        this.root.add(this.send)
    }

    override fn update(dt: Float) {
        let top = display.keyboardArea().y - 30
        this.line.place(6, top, 240, 24)
        this.send.place(250, top, 64, 24)
        this.root.update()
    }

    override fn draw() { clear(0x171633); this.root.draw() }
}

fn main() { run(Chat(), 320, 180, "Chat", 3) }
```

On a computer and in a browser the area is always empty. In tests, `keyboard=80` in an [input file](/guide/testing) opens a keyboard of that height.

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
