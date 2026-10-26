# Code editor

`game.ui.code` has an editor for code, for tools, consoles and games about programming. It stays fast in files with thousands of lines.

```rook
import game
import game.text as fonts
import game.ui as ui
import game.ui.code as code

class Tool extends App {
    private var root: ui.Root = ui.Root()
    private var area: code.CodeArea = code.CodeArea(code.Document("fn main() {\n}\n", code.rook()))

    override fn init() {
        this.root.add(this.area)
        this.area.changed.connect(fn(document: code.Document) { print(document.lineCount()) })
    }
    override fn update(dt: Float) {
        this.area.place(0, 0, canvasWidth(), canvasHeight())
        this.root.update()
    }
    override fn draw() {
        clear(0x141b26)
        this.root.draw()
    }
}

fn main() { run(Tool(), 480, 270, "Code", 2) }
```

A font whose characters are all as wide looks best. Set it with `root.theme.useFont()`, or only for the editor with `area.typeface = [font]`.

## Documents

A `Document` holds the text, its cursor and its history. Give every open file its own document and exchange `area.document` to switch between them.

```rook
import game.ui.code as code

fn main() {
    window(320, 180, "Document", 2)
    let document = code.Document("speed = 4", code.languageOf("main.rook"))
    document.select(code.Place(0, 0), code.Place(0, 5))
    document.insert("pace")
    print(document.text())
    document.undo()
    print(document.text())
}
```

Lines and columns count from 0. `text()` returns everything with the line ends that it came with. `version` changes with every edit, which tells whether a file still has to be saved.

`findNext("speed")` selects the next match and starts over at the end. `replaceAll("speed", "pace")` returns how many it replaced, and one `undo()` takes all of them back.

## Keys

| Keys | Action |
| --- | --- |
| Ctrl+C, Ctrl+X | Copy or cut the selection, or the line without one |
| Ctrl+Z, Ctrl+Y or Ctrl+Shift+Z | Undo and redo |
| Alt+Up, Alt+Down | Move lines. Shift copies them |
| Ctrl+Shift+K | Delete lines |
| Ctrl+Enter, Ctrl+Shift+Enter | New line below or above |
| Ctrl+Left, Ctrl+Right | Go by words. Shift selects them |
| Ctrl+Backspace, Ctrl+Delete | Delete a word |
| Ctrl+D | Select the word, then the next match |
| Ctrl+L | Select lines |
| Tab, Ctrl+], Ctrl+[ | Move code to the right or left |
| Ctrl+/ | Turn lines into comments and back |
| Ctrl+Up, Ctrl+Down | Scroll |

The editor has methods for the same actions, such as `moveLines(1)` and `deleteLines()`, for menus and buttons.

## Languages

`rook()`, `rksl()`, `json()` and `plain()` are ready to use, and `languageOf()` chooses by the name of a file. `Words` describes others.

```rook
import game.ui.code as code

fn main() {
    window(320, 180, "Shell", 2)
    let shell = code.Words("if then else fi for do done", "#", false)
    print(code.Document("if true; then echo # yes", shell).text())
}
```

## Mistakes and suggestions

`area.marks` underlines parts of lines. Add a `Mark` with the line, the first and last column and a message.

`area.suggest()` lists what may stand in place of the word before the cursor. Call it when `changed` is sent. The arrow keys choose, and <kbd>Enter</kbd> or a tap takes one.

```rook
import game.ui as ui
import game.ui.code as code

fn main() {
    window(320, 180, "Suggestions", 2)
    let root = ui.Root()
    let area = code.CodeArea(code.Document("fn main() {\n    sp\n}\n", code.rook()), 0, 0, 320, 180)
    root.add(area)
    area.goTo(1, 6)
    root.focus.focus(area)
    area.marks = [code.Mark(1, 4, 6, "unknown name")]
    area.suggest([code.Suggestion("speed", "Float"), code.Suggestion("spawn", "fn")])
    while running() {
        root.update()
        clear(0x121827)
        root.draw()
        present()
    }
}
```

## On phones

A finger scrolls, a tap places the cursor and opens the keyboard, and a long press selects a word and offers to copy or paste. The ends of a selection can be dragged. Above the keyboard are keys for symbols, the cursor and undo. Set `symbolKeys` to `false` to hide them.

Call `display.keyboardPan(false)` once, so that Android does not move the picture as well. The editor asks for a keyboard that does not correct words, but some keyboards do it anyway.
