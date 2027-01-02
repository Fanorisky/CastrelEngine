# Controls

This page shows each control of `game.ui`. All of them have `x`, `y`, `width`, `height`, `visible` and `enabled`. Controls that the player can change report it through a `changed` [signal](/guide/signals).

<LiveSample id="form" />

## Overview

| Control | Create it with | Result |
| --- | --- | --- |
| `Label` | `Label(text, x, y)` | Text. Change `value`. `wrap` breaks lines at a width |
| `Button` | `Button(text, x, y, w, h)` | `clicked`, `held` |
| `CheckBox` | `CheckBox(text, x, y)` | `checked`, `changed` |
| `Slider` | `Slider(x, y, w)` | `value`, `changed` |
| `ProgressBar` | `ProgressBar(x, y, w, h)` | Shows `value` from 0 to 1 |
| `TextInput` | `TextInput(x, y, w, h)` | `value`, `changed`, `submitted` |
| `Tabs` | `Tabs(names, x, y, w, h)` | `selected`, `value()`, `changed` |
| `Dropdown` | `Dropdown(names, x, y, w, h)` | `selected`, `value()`, `changed` |
| `List` | `List(x, y, w, h, rowHeight, make, show)` | [Rows that are used again](#long-lists), `chosen` |
| `Radio` | `Radio(names, x, y)` | `selected`, `value()`, `changed` |
| `Switch` | `Switch(text, x, y)` | `checked`, `changed` |
| `NumberInput` | `NumberInput(x, y, w, h)` | `value`, `changed`, with `minimum`, `maximum`, `step` and `decimals` |
| `ColorPicker` | `ColorPicker(color, x, y, w, h)` | `value`, `changed`, and `code()` such as `#6ea8fe` |
| `Tree` | `Tree(x, y, w, h, rowHeight)` | Entries that open, `picked` |
| `Table` | `Table(x, y, w, h, rowHeight, columns, cell)` | Columns that sort, `chosen` |
| `Split` | `Split(first, second, x, y, w, h)` | Two parts with an edge that moves, `position` |
| `RichLabel` | `RichLabel(text, x, y)` | [Text with colors, pictures and links](/guide/text), `linked` |
| `Toasts` | `Toasts()` | Short notes, with `show(text)` |
| `Image` | `Image(region, x, y)` | A [region](/guide/sprites#named-regions) with a `tint` |
| `Panel` | `Panel(x, y, w, h)` | A background for other controls |
| `Dialog` | `Dialog(x, y, w, h)` | A panel that blocks the rest |
| `Tooltip` | `Tooltip(target, text)` | A hint for another control |

`Tree` and `Table` are in `game.ui.data`. `Radio`, `Switch`, `NumberInput`, `ColorPicker`, `Split`, `RichLabel`, `Toasts`, `ContextMenu` and the ready themes are in `game.ui.widgets`. Import them where you need them, so that other programs stay small.

## Settings screen

```rook
import game
import game.ui as ui

class Settings extends App {
    var root: ui.Root = ui.Root()
    var volume: ui.Slider = ui.Slider(20, 34, 160)
    var hints: ui.CheckBox = ui.CheckBox("Show hints", 20, 62)
    var level: ui.Dropdown = ui.Dropdown(["Easy", "Normal", "Hard"], 20, 90, 160, 20)

    override fn init() {
        this.root.width = 320
        this.root.height = 180
        this.volume.value = 0.8
        this.volume.step = 0.1
        this.hints.checked = true
        this.level.select(1)
        this.volume.changed.connect(fn(value: Float) { print("volume ${value}") })
        this.level.changed.connect(fn(index: Int) { print("level ${index}") })
        this.root.add(ui.Label("Volume", 20, 20))
        this.root.add(this.volume)
        this.root.add(this.hints)
        this.root.add(this.level)
        this.root.add(ui.Tooltip(this.hints, "Tips appear on loading screens"))
    }

    override fn update(dt: Float) { this.root.update() }
    override fn draw() { clear(0x171b2b); this.root.draw() }
}

fn main() { run(Settings(), 320, 180, "Settings", 3) }
```

A slider goes from `minimum` to `maximum`, which start at 0 and 1. `step` is the change per key press. A tooltip appears after the pointer or focus rests on its target for `delay` steps, which starts at 24.

Functions connected to a button's `held` signal run once it is held for half a second. The button then sends no `clicked`.

## Text input

```rook
import game
import game.ui as ui

class Login extends App {
    var root: ui.Root = ui.Root()
    var name: ui.TextInput = ui.TextInput(80, 70, 160, 22)

    override fn init() {
        this.root.width = 320
        this.root.height = 180
        this.name.placeholder = "Your name"
        this.name.maxBytes = 24
        this.name.submitted.connect(fn(value: String) { print("hello ${value}") })
        this.root.add(this.name)
        this.root.focus.focus(this.name)
    }

    override fn update(dt: Float) { this.root.update() }
    override fn draw() { clear(0x171b2b); this.root.draw() }
}

fn main() { run(Login(), 320, 180, "Login", 3) }
```

The field supports accents, undo with **Ctrl+Z** and **Ctrl+Y**, selection with **Shift** or the mouse, copying with **Ctrl+C**, **Ctrl+X** and **Ctrl+V**, **Ctrl+A**, **Home** and **End**. Line breaks in pasted text become spaces. **Enter** sends `submitted`. On a phone the keyboard opens with the focus. Set a [font](/guide/ui-layout#colors-and-fonts) with the letters your players need, because the built-in one has only capitals.

`maxBytes` limits the stored size. Plain English letters take one byte and others up to four.

`TextArea(x, y, width, height)` is the same field with several lines. Long lines break, and the text scrolls. **Enter** starts a new line there, and **Ctrl+Enter** sends `submitted`. Call `undo()` and `redo()` for buttons on a phone.

## Dialogs

A `Dialog` starts hidden. `show()` opens it, and only its own controls react until `close(accepted)`.

<LiveSample id="dialog" />

```rook
import game
import game.ui as ui

class Exit extends App {
    var root: ui.Root = ui.Root()
    var ask: ui.Dialog = ui.Dialog(70, 50, 180, 80)

    override fn init() {
        this.root.width = 320
        this.root.height = 180
        let leave = ui.Button("Leave", 110, 145, 100, 24)
        leave.clicked.connect(fn(click: Int) { this.ask.show() })
        this.root.add(leave)

        this.ask.add(ui.Label("Leave the game?", 114, 66))
        let yes = ui.Button("Yes", 84, 92, 70, 24)
        let no = ui.Button("No", 166, 92, 70, 24)
        yes.clicked.connect(fn(click: Int) { this.ask.close(true) })
        no.clicked.connect(fn(click: Int) { this.ask.close(false) })
        this.ask.add(yes)
        this.ask.add(no)
        this.ask.closed.connect(fn(accepted: Bool) { if accepted { quit() } })
        this.root.add(this.ask)
    }

    override fn update(dt: Float) { this.root.update() }
    override fn draw() { clear(0x171b2b); this.root.draw() }
}

fn main() { run(Exit(), 320, 180, "Exit", 3) }
```

**Esc**, gamepad B and Back on Android close a dialog with `false`. The game quits on **Esc** only while no dialog is open. Children of a dialog or panel use positions on the canvas, not inside the panel.

## Long lists

A `List` only has controls for the rows on the screen, so ten thousand items cost about as much as a hundred. `make` creates the control of a row, and `show` fills it for an item. Both run again and again, so keep your data outside of the controls.

<LiveSample id="components" />

```rook
import game
import game.ui as ui

class Bag extends App {
    var root: ui.Root = ui.Root()

    override fn init() {
        this.root.place(0, 0, 320, 180)
        let list = ui.List(60, 10, 200, 160, 24, fn() -> ui.Button { return ui.Button("", 0, 0, 0, 0) },
                           fn(row: ui.Button, index: Int) { row.label = "Item ${index + 1}" })
        list.count = 10000
        list.spacing = 2
        list.chosen.connect(fn(index: Int) { list.selected = index })
        this.root.add(list)
    }

    override fn update(dt: Float) { this.root.update() }
    override fn draw() { clear(0x171b2b); this.root.draw() }
}

fn main() { run(Bag(), 320, 180, "Bag", 3) }
```

| Member | Use |
| --- | --- |
| `count` | The number of items |
| `columns`, `columnWidth` | A grid. With a width, the list shows as many columns as fit |
| `selected`, `current` | The marked item, and the one with the focus |
| `chosen`, `held` | An item was clicked, or held down for a moment |
| `refresh()` | Shows all rows again after the data changed |
| `scrollTo(index)` | Brings an item into view |

`Tree` and `Table` are lists too. A tree shows `TreeNode` entries, and a table asks for the text of each cell. Clicking a title sorts by it, and dragging the edge between two titles changes the width.

```rook
import game
import game.ui as ui
import game.ui.data as data
import game.ui.widgets as widgets

class World extends App {
    var root: ui.Root = ui.Root()
    var names: [String] = ["Ada", "Bram", "Cleo"]
    var points: [Int] = [420, 95, 310]

    override fn init() {
        this.root.place(0, 0, 320, 180)
        let tree = data.Tree(0, 0, 0, 0, 20)
        let world = tree.root("World")
        world.open = true
        world.add("Harbour")
        world.add("Forest")
        tree.picked.connect(fn(node: data.TreeNode) { print(node.label) })

        let game = this
        let columns = [data.TableColumn("Name", 60, 1), data.TableColumn("Points", 70, 0, true)]
        let table = data.Table(0, 0, 0, 0, 20, columns, fn(row: Int, column: Int) -> String {
            return match column { 0 => game.names[row], _ => "${game.points[row]}" }
        })
        table.count = 3
        table.sort(1, false)

        let split = widgets.Split(tree, table, 10, 10, 300, 160)
        split.position = 0.35
        this.root.add(split)
    }

    override fn update(dt: Float) { this.root.update() }
    override fn draw() { clear(0x171b2b); this.root.draw() }
}

fn main() { run(World(), 320, 180, "World", 3) }
```

`chosen` of a table gives the row of your data, whatever the order on the screen is. Call `refresh()` after the data changed.

## Drag and drop

Set `draggable` on what can be picked up, and `onDrop` on what takes it. A mouse drags at once. In a list, a finger has to rest on the item for a moment, so that swiping still scrolls. **X** or gamepad X picks up the item with the focus, the arrows move it, **Enter** drops it and **Esc** puts it back.

<LiveSample id="inventory" />

```rook
import game
import game.ui as ui

class Swap extends App {
    var root: ui.Root = ui.Root()
    var items: [String] = ["Sword", "Bow", "", "Potion", "", ""]

    override fn init() {
        this.root.place(0, 0, 320, 180)
        let game = this
        let list = ui.List(50, 40, 220, 100, 48, fn() -> ui.Button {
            let slot = ui.Button("", 0, 0, 0, 0)
            slot.draggable = true
            slot.onDrop(fn(drop: ui.Drop) {
                let old = game.items[drop.to]
                game.items[drop.to] = game.items[drop.from]
                game.items[drop.from] = old
            })
            return slot
        }, fn(slot: ui.Button, index: Int) { slot.label = game.items[index] })
        list.columns = 3
        list.spacing = 4
        list.count = this.items.length
        this.root.add(list)
        this.list = [list]
    }
    var list: [ui.List<ui.Button>] = []

    override fn update(dt: Float) { this.list[0].refresh(); this.root.update() }
    override fn draw() { clear(0x171b2b); this.root.draw() }
}

fn main() { run(Swap(), 320, 180, "Swap", 3) }
```

`Drop` has the `source` and the `target`, and their items as `from` and `to`. For controls outside of a list, `from` and `to` are the `rank` that you gave them.

## Menus

A `ContextMenu` opens at the pointer, or at the control for keys and gamepads. It closes with a click elsewhere, **Esc** or Back.

```rook
import game
import game.ui as ui
import game.ui.widgets as widgets

class Garden extends App {
    var root: ui.Root = ui.Root()
    var toasts: widgets.Toasts = widgets.Toasts()

    override fn init() {
        this.root.place(0, 0, 320, 180)
        let plant = ui.Button("Right click me", 90, 70, 140, 30)
        let menu = widgets.ContextMenu()
        menu.add("Water", fn() { this.toasts.show("It grows") }, "W")
        menu.separator()
        let seeds = menu.submenu("Plant")
        for name in ["Rose", "Fern"] { seeds.add(name, fn() { this.toasts.show(name) }) }
        menu.attach(plant)
        this.root.add(plant)
        this.root.add(this.toasts)
    }

    override fn update(dt: Float) { this.root.update() }
    override fn draw() { clear(0x171b2b); this.root.draw() }
}

fn main() { run(Garden(), 320, 180, "Garden", 3) }
```

`root.open(panel, x, y)` shows any control above all others in the same way, and `root.close(panel)` removes it. A `Dropdown` with `floating = true` opens there too, instead of pushing the controls below it away.

## Your own control

Extend `Control` and override what you need. `activate` handles Enter, Space and clicks, `adjust` handles Left and Right.

```rook
import game
import game.graphics as gfx
import game.ui as ui

class Stars extends ui.Control {
    var value: Int = 3
    constructor(x: Float, y: Float) {
        this.place(x, y, 100, 20)
        this.focusable = true
    }
    override fn adjust(step: Int) { this.value = int(clamp(this.value + step, 0, 5)) }
    override fn pointerClick(x: Float, y: Float) { this.value = int((x - this.x) / 20) + 1 }
    override fn draw() {
        if this.focused { rect(this.x, this.y + 20, this.width, 2, this.theme.focus) }
        for i in 0..5 {
            var color = this.theme.muted
            if i < this.value { color = this.theme.accent }
            gfx.disk(this.x + 10 + i * 20, this.y + 10, 7, gfx.Color(color))
        }
    }
}

class Rating extends App {
    var root: ui.Root = ui.Root()
    override fn init() {
        this.root.width = 320
        this.root.height = 180
        this.root.add(Stars(110, 80))
    }
    override fn update(dt: Float) { this.root.update() }
    override fn draw() { clear(0x171b2b); this.root.draw() }
}

fn main() { run(Rating(), 320, 180, "Rating", 3) }
```

These are the functions that a control can override:

| Function | When it runs |
| --- | --- |
| `draw()` | Once per frame. Draw at `this.x` and `this.y` on the canvas |
| `update()` | In every step while the control is visible and enabled |
| `measure()` | Before the layout. Set `width` and `height` if the content decides them |
| `activate()` | A click, **Enter**, **Space** or the A button |
| `pointerClick(x, y)` | A click, with its place. It calls `activate()` unless you override it |
| `adjust(step)` | Left sends -1, right sends 1 |
| `navigate(step)` | Up sends -1, down sends 1. Return `true` to use it, or the focus moves on |
| `focusEntered()` | The focus arrived with a key or a gamepad |
| `holdsPointer()` | Return `true` if a drag belongs to the control and not to the list around it |
| `holds()`, `hold()` | Return `true` from `holds()`, and a long press runs `hold()` instead of `activate()` |

Only a control with `focusable = true` gets clicks and keys. For text, use the theme, so that it follows the font of the player: `this.theme.write(text, x, y, color)`, with `measure(text)` for the width and `lineHeight()` for the height. `writeWrapped` and `wrappedHeight` do the same for several lines.

## Popups and menus of your own

`control.popUp(panel)` shows any control below another one, or beside it with `popUp(panel, true)`. It closes with a click elsewhere, **Esc** or Back, and the focus returns. `onMenu` runs for a right click, a long press, **Shift+F10** and the Y button.

```rook
import game
import game.ui as ui

class Chest extends App {
    var root: ui.Root = ui.Root()
    var chest: ui.Button = ui.Button("Chest", 110, 70, 100, 24)

    override fn init() {
        this.root.place(0, 0, 320, 180)
        this.root.add(this.chest)
        let chest = this.chest
        chest.clicked.connect(fn(click: Int) {
            let options = ui.Options(["Open", "Lock"], 20)
            let popup = ui.Popup(options, chest.width)
            options.chosen.connect(fn(index: Int) {
                chest.lowerPopup(popup)
                chest.label = options.items[index]
            })
            chest.popUp(popup)
        })
        chest.onMenu(fn(control: ui.Control, x: Float, y: Float) { chest.label = "Menu" })
        chest.takeFocus()
    }

    override fn update(dt: Float) { this.root.update() }
    override fn draw() { clear(0x171b2b); this.root.draw() }
}

fn main() { run(Chest(), 320, 180, "Chest", 3) }
```

Add a control to the root before you call `popUp` or `takeFocus` on it. They do nothing outside of a root.
