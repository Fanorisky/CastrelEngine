# Typing, clipboard and vibration

## Type text

Keys tell you which button was pressed. For names and chat, use typed text, which respects the keyboard layout and supports every script.

The easiest way is a [`TextInput`](/guide/ui-controls#text-input) from the user interface. It handles the cursor, selection and the on-screen keyboard. To build your own field, read `typedText()` in each step.

```rook
import game
import game.input as input
import game.text as fonts

class NameEntry extends App {
    var name: String = ""

    override fn init() { input.startTextInput() }

    override fn update(dt: Float) {
        this.name = this.name + input.typedText()
        if pressed("backspace") { this.name = fonts.backspace(this.name) }
        if this.name.length > 12 { this.name = substring(this.name, 0, 12) }
    }

    override fn draw() {
        clear(0x171633)
        text("NAME: ${this.name}", 40, 80, 0xffffff, 2)
    }

    override fn shutdown() { input.stopTextInput() }
}

fn main() { run(NameEntry(), 320, 180, "Name", 3) }
```

`startTextInput()` opens the on-screen keyboard on a phone and `stopTextInput()` closes it. Tell the system where your field is with `textInputArea(x, y, width, height, cursor)`, so that the keyboard does not cover it.

## Clipboard

```rook
import game
import game.system as system

class Room extends App {
    var note: String = "C TO COPY"

    override fn update(dt: Float) {
        if pressed("c") && system.setClipboard("ROOM-42") { this.note = "COPIED" }
        if pressed("v") { this.note = system.clipboard() }
    }

    override fn draw() {
        clear(0x171633)
        text(this.note, 20, 80, 0xffffff, 2)
    }
}

fn main() { run(Room(), 320, 180, "Clipboard", 3) }
```

Read the clipboard only when the player asks for it. A browser may show a permission question, and the game waits for the answer.

## Vibration

`system.vibrate(seconds, strength)` runs a phone's motor for up to 10 seconds. The strength goes from 0 to 1. It returns `false` where there is no motor, for example on a desktop.

```rook
import game
import game.system as system

class Hit extends App {
    override fn update(dt: Float) {
        if pressed("mouse1") { system.vibrate(0.05, 0.6) }
    }
    override fn draw() { clear(0x171633) }
}

fn main() { run(Hit(), 320, 180, "Vibration", 3) }
```

On Android, add the permission to `rook.json`. Browsers ignore the strength, and only some mobile browsers can vibrate.

```json
"platforms": { "android": { "permissions": ["VIBRATE"] } }
```

## The Back button

On Android, Back leaves the game. Call `input.trapBack(true)` to receive it as the key `"back"`, and use it to open a pause menu. In the title screen, turn it off again so that the player can leave.

```rook
import game
import game.input as input

class Level extends Scene {
    override fn enter() { input.trapBack(true) }
    override fn update(dt: Float) {
        if pressed("back") || pressed("p") { print("open the pause menu") }
    }
    override fn draw() { clear(0x171633) }
    override fn leave() { input.trapBack(false) }
}

class Game extends App {
    override fn init() { this.setScene(Level()) }
}

fn main() { run(Game(), 320, 180, "Back", 3) }
```
