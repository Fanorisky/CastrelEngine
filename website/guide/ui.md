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
