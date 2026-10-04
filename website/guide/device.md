# Typing, clipboard, links and vibration

## Type text

Keys tell you which button was pressed. For names and chat, use typed text, which respects the keyboard layout and supports every script.

The easiest way is a [`TextInput`](/guide/ui-controls#text-input) from the user interface. It handles the cursor, selection and the on-screen keyboard. Set its `keyboard` to `input.NUMBER`, `input.EMAIL` or `input.PASSWORD` for a fitting keyboard on phones. To build your own field, read `typedParts()` in each step. It cuts the text where Backspace was pressed, because phones correct a word by deleting and typing at once.

```rook
import game
import game.graphics as gfx
import game.input as input
import game.text as fonts

class NameEntry extends App {
    var name: String = ""
    var font: [fonts.Font] = []

    override fn init() {
        this.font = [fonts.load("DejaVuSans.ttf", 20)]
        input.startTextInput()
    }

    override fn update(dt: Float) {
        let parts = input.typedParts()
        for i in 0..parts.length {
            if i > 0 { this.name = fonts.backspace(this.name) }
            this.name += parts[i]
        }
        if this.name.length > 12 { this.name = substring(this.name, 0, 12) }
    }

    override fn draw() {
        clear(0x171633)
        this.font[0].draw("Name: ${this.name}", 40, 76, gfx.Color(0xffffff))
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

In a browser, `setClipboard` returns before the browser has decided, so `true` means only that the request was sent.

Read the clipboard only when the player asks for it. A browser may show a permission question, and the game waits for the answer.

## Files dropped on the window

Players on a computer can drag files from their folders onto the game, also in a browser. `drop.files()` lists them in the step in which they arrive, and is empty otherwise.

```rook
import bytes
import game
import game.drop as drop

class Import extends App {
    var note: String = "DROP A FILE"
    override fn update(dt: Float) {
        for file in drop.files() { this.note = "${file.name}: ${bytes.length(file.read())} BYTES" }
    }
    override fn draw() { clear(0x1b1f2e); text(this.note, 20, 80, 0xffffff, 8) }
}

fn main() { run(Import(), 320, 180, "Import", 3) }
```

Read a file at once. In a later step it may be gone. The mouse is where the files were dropped. Files from players can hold anything, so check them before you use them.

## Open a page

`system.openUrl("https://example.com")` shows a page in the browser and returns `false` when that fails. Only `http` and `https` addresses are accepted. In a web build, call it right after a click or a key, or the browser blocks it.

## Vibration

`system.vibrate(seconds, strength)` runs a phone's motor for up to 10 seconds. The strength goes from 0 to 1. It returns `false` where there is no motor, for example on a desktop.

```rook
import game
import game.system as system

class Hit extends App {
    override fn update(dt: Float) {
        if pressed("pointer") { system.vibrate(0.05, 0.6) }
    }
    override fn draw() { clear(0x171633) }
}

fn main() { run(Hit(), 320, 180, "Vibration", 3) }
```

On Android, add the permission to `rook.json`. Browsers ignore the strength, and only some mobile browsers can vibrate.

```json
"platforms": { "android": { "permissions": ["VIBRATE"] } }
```

Gamepads have two motors. `input.rumble(0, 0.8, 0.2, 0.3)` runs the heavy one of the first gamepad at 0.8 and the light one at 0.2 for 0.3 seconds. It returns `false` without such a gamepad.

## The Back button

On Android, Back leaves the game. Call `input.trapBack(true)` to receive it as the key `"back"`, and use it to open a pause menu. An open `ui.Dialog` closes on Back even without it. In the title screen, turn it off again so that the player can leave.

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
