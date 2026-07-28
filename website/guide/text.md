# Text and fonts

Castrel has a small built-in font for quick labels and can load TrueType and OpenType files for everything else.

<LiveSample id="fonts" />

## Load a font

Put a `.ttf` or `.otf` file in `assets` and load it at the size you need. The examples use `DejaVuSans.ttf` from the [example files](/guide/assets#files-for-the-examples).

```rook
import game
import game.graphics as gfx
import game.text as fonts

class Letter extends App {
    var font: [fonts.Font] = []

    override fn init() { this.font = [fonts.load("DejaVuSans.ttf", 16)] }

    override fn draw() {
        clear(0xf6ecd8)
        let font = this.font[0]
        let ink = gfx.Color(0x2b2440)
        font.draw("Déjà vu, señor!", 24, 24, ink)
        font.drawBox("Long text breaks into lines at the width you choose.",
                     24, 60, 180, fonts.LEFT, ink)
    }
}

fn main() { run(Letter(), 400, 225, "Letter", 2) }
```

The position is the top-left corner of the text. Letters are drawn at canvas resolution, so small canvases give rough letters. Use a larger canvas for text-heavy games, or [sharp drawing](/guide/window#sharp-or-pixelated).

## Align and measure

`drawBox(value, x, y, width, align, color)` places text inside a box of the given width. `align` is `LEFT`, `CENTER` or `RIGHT`.

```rook
import game
import game.graphics as gfx
import game.text as fonts

class Card extends App {
    var font: [fonts.Font] = []

    override fn init() { this.font = [fonts.load("DejaVuSans.ttf", 14)] }

    override fn draw() {
        clear(0x272145)
        let font = this.font[0]
        let story = "The lamp went out.\nSomeone was in the hall."
        let height = font.height(story, 200)
        gfx.roundedRect(90, 50, 220, height + 20, 8, gfx.Color(0x3c3560))
        font.drawBox(story, 100, 60, 200, fonts.CENTER, gfx.Color(0xffffff))
    }
}

fn main() { run(Card(), 400, 225, "Card", 2) }
```

| Method | Result |
| --- | --- |
| `width(value)` | Width of the text |
| `height(value, wrap)` | Height after line breaks. Use 0 for no wrapping |
| `lines(value, wrap)` | Number of lines |

`\n` starts a new line. Letters that the font file lacks cannot be shown, so choose a font that covers the languages of your game.

## Spacing and shadow

| Field of a font | Effect |
| --- | --- |
| `spacing` | Extra pixels between letters |
| `lineSpacing` | Extra pixels between lines. Negative values move them closer |
| `shadow` | A second copy behind the text, moved by this `Vec2` |
| `shadowColor` | Its color. Black with an alpha of 0.6 by default |

`width`, `height` and `lines` include the spacing. To use one file with several styles, make another `Font` from the same `handle`.

## Typewriter effect

`Typewriter` shows a text letter by letter. Lines break as in the whole text, so words do not jump to the next line while they appear.

```rook
import game
import game.graphics as gfx
import game.text as fonts

class Story extends App {
    var font: fonts.Font = fonts.Font(0, 14)
    var line: fonts.Typewriter = fonts.Typewriter("The lamp went out. Someone was in the hall.", 25)

    override fn init() { this.font = fonts.load("DejaVuSans.ttf", 14) }

    override fn update(dt: Float) {
        this.line.update(dt)
        if pressed("space") {
            if this.line.done() { this.line.start("Then the door closed.") } else { this.line.finish() }
        }
    }

    override fn draw() {
        clear(0x171633)
        this.line.draw(this.font, 40, 80, 200, fonts.LEFT, gfx.Color(0xffffff))
    }
}

fn main() { run(Story(), 320, 180, "Story", 3) }
```

For the built-in letters, draw a growing part of the text. `length` and `substring` count letters, so accents stay whole.

```rook
import game

class Dialog extends App {
    var line: String = "WHO GOES THERE?"
    var shown: Float = 0

    override fn update(dt: Float) {
        this.shown = min(this.line.length, this.shown + 20 * dt)
    }

    override fn draw() {
        clear(0x171633)
        text(substring(this.line, 0, int(this.shown)), 20, 80, 0xffffff, 2)
    }
}

fn main() { run(Dialog(), 320, 180, "Dialog", 3) }
```

To let the player type, see [text input](/guide/device#type-text). Menus take a font through their [theme](/guide/ui-layout#colors-and-fonts).

::: tip
Check the license of a font before you ship it. Many free fonts require their license file next to the game.
:::
