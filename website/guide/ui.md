# User interface

`game.ui` provides buttons, sliders, text fields and more. They work with a mouse, keyboard, gamepad and touch without extra code.

<LiveSample id="interface" />

## A first menu

Every interface starts with a `Root`. Give it the canvas size, add controls, update it once per step and draw it last.

```rook
import game
import game.ui as ui

class Menu extends App {
    var root: ui.Root = ui.Root()
    var note: ui.Label = ui.Label("Welcome", 90, 150)

    override fn init() {
        this.root.width = 320
        this.root.height = 180
        let start = ui.Button("Start", 90, 50, 140, 28)
        let leave = ui.Button("Quit", 90, 88, 140, 28)
        start.clicked.connect(fn(click: Int) { this.note.value = "Here we go" })
        leave.clicked.connect(fn(click: Int) { quit() })
        this.root.add(start)
        this.root.add(leave)
        this.root.add(this.note)
        this.root.focus.focus(start)
    }

    override fn update(dt: Float) { this.root.update() }

    override fn draw() {
        clear(0x171b2b)
        this.root.draw()
    }
}

fn main() { run(Menu(), 320, 180, "Menu", 3) }
```

Buttons report through a [signal](/guide/signals). Connect a function to `clicked` to react.

## Sharp text over a low-resolution world

Draw the world in `draw()` and put the controls in `drawUI()` on the app or its scene. Both use the same canvas units. The camera returns to the origin before the UI. The mouse, touch coordinates and control bounds stay in those units.

```rook
import game
import game.ui as ui
import game.text as fonts
import game.graphics as gfx

class Score extends App {
    var root: ui.Root = ui.Root()

    override fn init() {
        this.root.fill()
        this.root.theme.useFont(fonts.load("DejaVuSans.ttf", 14))
        this.root.add(ui.Button("Pause", 12, 12, 80, 28))
        this.root.cacheLayout = true
    }
    override fn update(dt: Float) { this.root.update() }
    override fn draw() {
        clear(0x171b2b)
        gfx.disk(160, 90, 40, gfx.Color(0xffaa60))
    }
    override fn drawUI() {
        gfx.smoothUI(true)
        this.root.draw()
    }
}

fn main() {
    let config = GameConfig(320, 180, "Score", 3)
    config.uiSharpness = ui.AUTO
    runWithConfig(Score(), config)
}
```

Both parts are needed: `uiSharpness` gives `drawUI()` its own resolution, and has no effect on controls drawn in `draw()`. [Sharp or pixelated](/guide/sharpness) compares the settings and lists what to check when it stays blocky.

A separate UI is at least as large as the logical canvas and the rendered world. Software uses the canvas for both. For small letters, load a font file. Enlarging the built-in pixel font preserves its blocks.

Finish render targets, filters and transforms before entering a separate UI. Castrel aligns static text, icons, rectangles and straight horizontal or vertical lines to physical pixels. Transforms can still move between pixels. For animation that changes the coordinates directly, call `gfx.snapUI(false)` before drawing it. Turn it back on with `gfx.snapUI(true)`. `gfx.smoothUI(true)` smooths upright rounded rectangles, disks and small paths without MSAA. Use it for icons. A filled or stroked [path](/guide/drawing) up to 128 screen pixels wide gets edges as fine as letters, unless it is rotated or has a gradient. Castrel draws it once and keeps the picture. It can cost more on small canvases. Each separate UI frame starts with alignment on and smooth curves off.

## Reusing layout and painted panels

Castrel keeps recent short text layouts per font. Changing a label's position or tint can reuse the same glyph positions. Long runs bypass the cache.

For a stable tree, set `root.cacheLayout = true`. Moving controls with `place()`, changing anchors with `setAnchor()`, adding or removing children, scrolling, changing the root's font size and resizing a filled root trigger layout again. After writing a field such as `label.value`, `visible`, padding or font spacing directly, call `control.invalidateLayout()`. Use `root.reflow()` to measure immediately. Leave caching off for trees that change on every update.

For a static opaque background with expensive decoration, use `game.ui.cache.Panel`. Draw it outside active render targets and transforms. The callback paints in local coordinates. It runs again after a size, density, background or graphics context change. Call `invalidate()` when content or assets change. Draw hover, caret, focus and other moving details on top each frame.

```rook
import game
import game.ui as ui
import game.ui.cache as cache
import game.graphics as gfx

class Card extends App {
    var panel: cache.Panel = cache.Panel()
    override fn draw() { clear(0x121426) }
    override fn drawUI() {
        this.panel.draw(16, 16, 180, 64, 0x243047, fn() {
            gfx.disk(28, 32, 14, gfx.Color(0x60e2bb))
            text("Inventory", 54, 28, 0xffffff, 1)
        })
    }
    override fn dispose() { this.panel.dispose() }
}

fn main() {
    let config = GameConfig(320, 180, "Card", 3)
    config.uiSharpness = ui.AUTO
    runWithConfig(Card(), config)
}
```

A panel uses a render target sized to its bounds. Software and panels larger than 4096 pixels on either side paint directly every frame. Caching saves repeated drawing at the cost of GPU memory and a copy of the panel each frame.

## Focus

One control at a time has the focus, shown by an outline. Keyboard and gamepad input goes to it.

| Input | Effect |
| --- | --- |
| **Tab**, **Up**, **Down**, direction pad, left stick | Move the focus |
| **Enter**, **Space**, gamepad A | Activate the control |
| **Left**, **Right**, direction pad, left stick | Change a slider, tab or list |
| Click or tap | Focus and activate |
| Right click, long press, **Shift+F10**, gamepad Y | Open the [menu](/guide/ui-controls#menus) of a control |
| Drag, **X** or gamepad X | Pick up a control that [can be dragged](/guide/ui-controls#drag-and-drop) |

Gamepad players need a starting point, so focus the first button when a menu opens, as above with `root.focus.focus(start)`.

A held key or direction repeats after a short pause. All connected gamepads can move the focus.

When buttons lie on top of a running game, the keys that move the player would move the focus too. Set `root.focus.navigation = false` there, and the buttons react only to clicks and taps.

## Several screens

Give each [scene](/guide/scenes) its own root. A root does nothing unless you update it. When a scene ends, call `root.dispose()` in `leave`. It drops the focus and closes the on-screen keyboard.

To hide part of an interface, set `visible` to `false` on a control. Its children disappear with it. `enabled = false` keeps it visible but faded and unusable.

## Next

- [Controls](/guide/ui-controls) lists every control with its settings.
- [Interfaces from files](/guide/ui-files) describes pages in a file that the compiler checks.
- [Data in interfaces](/guide/ui-data) and [Style sheets](/guide/ui-styles) let a page follow the game and move.
- [Windows, forms and game controls](/guide/ui-parts) shows the larger parts.
- [Layout and themes](/guide/ui-layout) explains rows, columns, anchors, colors and fonts.
