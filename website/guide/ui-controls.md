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
| `Image` | `Image(region, x, y)` | A [region](/guide/sprites#named-regions) with a `tint` |
| `Panel` | `Panel(x, y, w, h)` | A background for other controls |
| `Dialog` | `Dialog(x, y, w, h)` | A panel that blocks the rest |
| `Tooltip` | `Tooltip(target, text)` | A hint for another control |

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
