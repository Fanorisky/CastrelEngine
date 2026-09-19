# Layout and themes

You can place controls by hand, or let containers and anchors do it.

## Rows, columns and grids

A container measures its children and places them. When a child grows or hides, the others move.

```rook
import game
import game.ui as ui

class Inventory extends App {
    var root: ui.Root = ui.Root()

    override fn init() {
        this.root.width = 320
        this.root.height = 180
        let page = ui.Column(20, 16, 10)
        let top = ui.Row(0, 0, 8)
        top.add(ui.Button("Weapons", 0, 0, 80, 22))
        top.add(ui.Button("Potions", 0, 0, 80, 22))
        let slots = ui.Grid(0, 0, 6, 4)
        for i in 0..18 { slots.add(ui.Button("${i + 1}", 0, 0, 30, 30)) }
        page.add(top)
        page.add(slots)
        this.root.add(page)
    }

    override fn update(dt: Float) { this.root.update() }
    override fn draw() { clear(0x171b2b); this.root.draw() }
}

fn main() { run(Inventory(), 320, 180, "Inventory", 3) }
```

| Container | Create it with |
| --- | --- |
| `Column` | `Column(x, y, spacing)` |
| `Row` | `Row(x, y, spacing)` |
| `Grid` | `Grid(x, y, columns, spacing)` |
| `ScrollView` | `ScrollView(x, y, w, h)`, a column that scrolls |
| `Menu` | `Menu(x, y, spacing)`, a column of buttons that sends the chosen label |

The position of a child inside a container is ignored, so pass 0. Its size counts. `style.padding` adds space around the content.

```rook
import game
import game.ui as ui

class Title extends App {
    var root: ui.Root = ui.Root()

    override fn init() {
        this.root.width = 320
        this.root.height = 180
        let menu = ui.Menu(100, 50, 6)
        for label in ["Continue", "New game", "Quit"] { menu.item(label, 120, 24) }
        menu.chosen.connect(fn(label: String) { print(label) })
        this.root.add(menu)
    }

    override fn update(dt: Float) { this.root.update() }
    override fn draw() { clear(0x171b2b); this.root.draw() }
}

fn main() { run(Title(), 320, 180, "Title", 3) }
```

A `ScrollView` moves with the mouse wheel, follows the focus, and glides when a finger or the mouse drags it. Buttons inside of a list that scrolls react when the finger lifts, so a swipe never presses one. A thin bar at the right shows the position. Set `scrollbar` to `false` to hide it.

| Field of `ScrollView` | Effect |
| --- | --- |
| `horizontal` | The children lie in a row and scroll sideways. Inside of a list, the first move decides which of the two scrolls |
| `bounce` | The list can be pulled past its end and springs back |
| `snap` | Comes to rest at multiples of this distance, such as the width of a page |

Built-in controls outside of the visible part are not drawn. For thousands of rows, use a [`List`](/guide/ui-controls#long-lists).

## Sizes that adapt

The same page can fit a phone and a wide monitor. Every control has a `sizing` with limits and a share of the room, and containers can align, stretch and wrap what they hold.

<LiveSample id="settings" />

```rook
import game
import game.ui as ui

class Options extends App {
    var root: ui.Root = ui.Root()

    override fn init() {
        let page = ui.Column(0, 0, 8)
        page.filled = true
        page.style.padding = ui.Padding(12, 12, 12, 12)
        page.itemsX = ui.STRETCH
        page.sizing.partWidth = 0.9
        page.sizing.maxWidth = 240
        page.setAnchor(ui.Anchor(0.5, 0.5))

        let line = ui.Row(0, 0, 8)
        line.itemsY = ui.CENTER
        line.add(ui.Label("MUSIC", 0, 0))
        let music = ui.Slider(0, 0, 40)
        music.sizing.grow = 1
        line.add(music)
        page.add(line)

        let note = ui.Label("THIS TEXT BREAKS WHERE THE PAGE ENDS.", 0, 0)
        note.wrap = ui.FIT
        page.add(note)
        this.root.add(page)
    }

    override fn update(dt: Float) {
        this.root.place(0, 0, canvasWidth(), canvasHeight())
        this.root.update()
    }
    override fn draw() { clear(0x171b2b); this.root.draw() }
}

fn main() { run(Options(), 320, 180, "Options", 3) }
```

| Field of `sizing` | Effect |
| --- | --- |
| `partWidth`, `partHeight` | A share of the room, so 0.5 is half of it |
| `minWidth`, `maxWidth`, `minHeight`, `maxHeight` | Limits in pixels, where 0 means none |
| `grow` | Takes the room that is left in a row or column, shared by weight |
| `alignX`, `alignY` | Places this child itself, instead of `itemsX` and `itemsY` |

| Field of a container | Effect |
| --- | --- |
| `itemsX`, `itemsY` | `ui.START`, `CENTER`, `END` or `STRETCH` for all children |
| `spread` | Where the line goes when there is room left. `ui.BETWEEN` shares it between the children |
| `stackBelow` | A row becomes a column when it is narrower than this |
| `wraps` | Continues on the next line when a row is full |
| `filled` | Draws a background in the color `style.fill` |

`Label.wrap = ui.FIT` breaks the text at the width that its container gives it.

## Anchors

An anchor ties a control to a spot of its parent, which keeps an interface in place when the canvas changes size. The first two numbers go from 0 (left, top) to 1 (right, bottom). The other two shift it in pixels.

```rook
import game
import game.graphics as gfx
import game.ui as ui

class Hud extends App {
    var root: ui.Root = ui.Root()

    override fn init() {
        gfx.scaleMode("expand")
        let pause = ui.Button("II", 0, 0, 24, 20)
        pause.setAnchor(ui.Anchor(1, 0, -8, 8))
        let start = ui.Button("Start", 0, 0, 100, 26)
        start.setAnchor(ui.Anchor(0.5, 0.5))
        this.root.add(pause)
        this.root.add(start)
    }

    override fn update(dt: Float) {
        this.root.width = canvasWidth()
        this.root.height = canvasHeight()
        this.root.update()
    }

    override fn draw() { clear(0x171b2b); this.root.draw() }
}

fn main() {
    let config = GameConfig(320, 180, "HUD", 3)
    config.resizable = true
    runWithConfig(Hud(), config)
}
```

`root.fill()` does both lines at once, and keeps the interface [clear of the notch](/guide/window#keep-clear-of-the-notch) of a phone. `root.fill(false)` uses the whole canvas.

## Colors and fonts

`root.theme` sets the look of all controls. `style` changes a single one.

```rook
import game
import game.text as fonts
import game.ui as ui

class Styled extends App {
    var root: ui.Root = ui.Root()

    override fn init() {
        this.root.width = 640
        this.root.height = 360
        let theme = this.root.theme
        theme.useFont(fonts.load("DejaVuSans.ttf", 16))
        theme.surface = 0x3c3560
        theme.hover = 0x51497f
        theme.accent = 0xff9f68
        theme.radius = 8
        let play = ui.Button("Play", 220, 130, 200, 40)
        play.style.fill = 0xff9f68
        play.style.foreground = 0x2b2440
        this.root.add(play)
        this.root.add(ui.Button("Options", 220, 184, 200, 40))
    }

    override fn update(dt: Float) { this.root.update() }
    override fn draw() { clear(0x272145); this.root.draw() }
}

fn main() { run(Styled(), 640, 360, "Theme", 2) }
```

| Theme field | Used for |
| --- | --- |
| `surface`, `hover` | Buttons and panels, normal and under the pointer |
| `field` | Text fields, tabs and bars |
| `foreground`, `muted` | Text, and text with less weight |
| `accent` | Checks, slider fill and the selected tab |
| `focus` | The focus outline |
| `radius` | Roundness of corners |
| `press`, `selection` | A pressed control, and the chosen row of a list |
| `outline` | A line around surfaces, where -1 draws none |
| `shadow` | How dark the shadow of dialogs and menus is, up to 1 |
| `touchSize` | The smallest size for a finger. Taps close to a smaller control still count for it |
| `motion` | The seconds that dialogs and menus take to appear, where 0 shows them at once |

`widgets.darkTheme()` and `widgets.lightTheme()` are ready to use, and take an accent color. `style.hover`, `press`, `focus` and `disabled` change the background of a single control in that state.

```rook
import game
import game.ui as ui
import game.ui.widgets as widgets

fn main() {
    let root = ui.Root()
    root.theme = widgets.lightTheme(0xc2410c)
    root.theme.touchSize = 40
}
```

Without a font, controls use the built-in capitals.
