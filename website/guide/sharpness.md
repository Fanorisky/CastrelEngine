# Sharp or pixelated

A new game looks pixelated on purpose. It draws on a small canvas, such as 320 by 180, and Castrel enlarges that picture to the window. This page shows how to change that, and which setting to pick.

<LiveSample id="sharpness" />

## Pick one

| Your game | Write this | Result |
| --- | --- | --- |
| Pixel art, and the blocky letters belong to it | Nothing | Everything keeps its pixels |
| Pixel art or heavy 3D, with menus that are easy to read | [`config.uiSharpness = ui.AUTO` and `drawUI()`](#only-the-interface) | The world keeps its pixels, the interface is sharp |
| Smooth 2D or 3D, or an app | [`gfx.sharp()` and `gfx.antialias()`](#everything) | World and interface are sharp |

You need only one of them. `gfx.sharp()` makes the interface sharp too, so `uiSharpness` adds nothing to it unless you limit the world, as in [sharp 3D that stays fast](#sharp-3d-that-stays-fast).

Your coordinates never change. A button at 12, 12 stays there, and the mouse uses the same units.

## Everything

Call both functions once in `init`.

```rook
import game
import game.graphics as gfx

class Smooth extends App {
    override fn init() {
        gfx.sharp()
        gfx.antialias()
    }

    override fn draw() {
        clear(0x171b2b)
        gfx.disk(160, 90, 50, gfx.Color(0xffaa60))
    }
}

fn main() { run(Smooth(), 320, 180, "Smooth", 3) }
```

`gfx.sharp()` uses the pixels of the screen. `gfx.antialias()` then smooths the steps that remain on slanted and round edges.

### What the number means

`gfx.sharp(2)` is a limit, not a quality level. It allows at most 2 screen pixels for each canvas unit in each direction. Castrel never draws more pixels than the screen shows.

A 640 by 360 canvas on a 1920 by 1080 screen has 3 screen pixels per unit:

| Call | Picture size | Pixels to draw |
| --- | --- | --- |
| `gfx.sharp(1)`, the default | 640 × 360 | 1× |
| `gfx.sharp(2)` | 1280 × 720 | 4× |
| `gfx.sharp(3)` | 1920 × 1080 | 9× |
| `gfx.sharp()`, the same as `gfx.sharp(16)` | 1920 × 1080 | 9× |

So use `gfx.sharp()` and lower the number only when a slow device needs it. `gfx.sharpness()` returns what you got.

## Only the interface

This takes two steps, and both are needed:

1. Set `config.uiSharpness` before the game starts.
2. Draw the interface in `drawUI()` instead of `draw()`.

```rook
import game
import game.text as fonts
import game.ui as ui

class Retro extends App {
    var root: ui.Root = ui.Root()

    override fn init() {
        this.root.fill()
        this.root.theme.useFont(fonts.load("DejaVuSans.ttf", 14))
        this.root.add(ui.Button("Pause", 12, 12, 80, 28))
    }

    override fn update(dt: Float) { this.root.update() }

    override fn draw() {
        clear(0x171b2b)
        circle(160, 90, 40, 0xffaa60)
    }

    override fn drawUI() { this.root.draw() }
}

fn main() {
    let config = GameConfig(320, 180, "Retro", 3)
    config.uiSharpness = ui.AUTO
    runWithConfig(Retro(), config)
}
```

| `config.uiSharpness` | Use it when |
| --- | --- |
| `ui.INHERIT` | The interface should look like the world. This is the default |
| `ui.AUTO` | You want a sharp interface. It draws at most about 3.7 million pixels, which covers a 2560 × 1440 screen. Change that with `config.uiPixelBudget` |
| `ui.NATIVE` | It must match the screen exactly, also on a 4K display |
| A number, such as `2` | You want to set the limit yourself, as in `gfx.sharp(2)` |

Start with `ui.AUTO`. In [scenes](/guide/scenes), override `drawUI()` on the scene.

## Sharp 3D that stays fast

Each pixel of a 3D world computes light and shadow, so a sharp world costs far more than a sharp interface. Give the interface its own resolution, and let Castrel lower the world when frames come late.

```rook
import game
import game.quality as quality
import game.text as fonts
import game.ui as ui
import three
import three.mesh as mesh
import three.scene as scene

class Arena extends App {
    var world: scene.World = scene.World()
    var quality: quality.Adaptive = quality.Adaptive(0.5, 1)
    var root: ui.Root = ui.Root()

    override fn init() {
        this.world.addChild(mesh.cube())
        this.world.camera.eye = Vec3(0, 1.6, -5)
        this.root.fill()
        this.root.theme.useFont(fonts.load("DejaVuSans.ttf", 18))
        this.root.add(ui.Label("Wave 1", 16, 16))
    }

    override fn update(dt: Float) {
        this.world.update(dt)
        this.root.update()
    }

    override fn draw() {
        this.quality.updateWorld()
        clear(0)
        this.world.draw()
    }

    override fn drawUI() { this.root.draw() }
}

fn main() {
    let config = GameConfig(640, 360, "Arena", 2)
    config.sharpness = 16
    config.antialias = 4
    config.uiSharpness = ui.AUTO
    runWithConfig(Arena(), config)
}
```

`config.sharpness` and `config.antialias` do the same as the two functions. Use them when you already have a `GameConfig`. [Sharpness that adapts](/guide/performance#sharpness-that-adapts) explains the controller.

## Still not sharp?

| What you see | Reason | Fix |
| --- | --- | --- |
| `uiSharpness` changes nothing | The interface is drawn in `draw()` | Move `root.draw()` to `drawUI()` |
| `drawUI()` is as blocky as the world | `uiSharpness` is not set | Set `config.uiSharpness = ui.AUTO` |
| Shapes are sharp, letters are blocky | The built-in font is made of pixels | Load a [font file](/guide/text) |
| Shapes are sharp, pictures are not | An image keeps the pixels of its file | Use a larger image |
| Something from a render target is blurry | The target keeps the size you gave it | Make the [target](/guide/effects#render-to-a-texture) larger |
| Nothing changes at all | The window is as small as the canvas, or the game runs without OpenGL | Enlarge the window. Look for the line `Castrel OpenGL` in the terminal |
| It is sharp but slow | Too many pixels | Lower the limit to `gfx.sharp(2)`, then `gfx.antialias(2)` |
