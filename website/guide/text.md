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

## Several colors in one text

`RichText` lays out a paragraph with colors, fonts, images and links. Tags in the text choose them.

<LiveSample id="rich-text" />

```rook
import game
import game.graphics as gfx
import game.richtext as richtext
import game.text as fonts

class Quest extends App {
    var quest: [richtext.RichText] = []

    override fn init() {
        let font = fonts.load("DejaVuSans.ttf", 14)
        let line = richtext.RichText(font, "Bring <gold>40 crowns</> to <@smith>the smith</>.", 240)
        line.style("gold", gfx.Color(0xffd166))
        this.quest.push(line)
    }

    override fn update(dt: Float) {
        if pressed("pointer") && this.quest[0].linkAt(mouseX() - 40, mouseY() - 60) == "smith" {
            this.quest[0].set("He lives <#ff8f70>behind the mill</>.")
        }
    }

    override fn draw() {
        clear(0x171633)
        this.quest[0].draw(40, 60)
    }
}

fn main() { run(Quest(), 320, 180, "Quest", 3) }
```

| Tag | Meaning |
| --- | --- |
| `<gold>text</>` | A style, added with `style(name, color, [font])`. The font is optional |
| `<#ff8800>text</>` | A color |
| `<:coin>` | An image in the line, added with `icon(name, image, width, height)`, or with `iconPart` from a sheet |
| `<@smith>text</>` | A link. `linkAt(x, y)` returns its name for a place in the text |
| `<<` | The character `<` itself |

`draw(x, y, visible)` draws only the first letters, and `length()` counts them, for text that appears as it is spoken. `height()` tells how much room the paragraph needs.

## Fonts for every size

A font from `fonts.load` draws its letters for one size. Text that zooms or grows is sharper, and needs less memory, with a scalable font:

```rook
import game
import game.graphics as gfx
import game.text as fonts

class Title extends App {
    var font: fonts.Font = fonts.Font(0, 24)
    var time: Float = 0

    override fn init() {
        gfx.sharp()
        this.font = fonts.scalable("DejaVuSans.ttf", 24)
        this.font.outline = 2
        this.font.outlineColor = gfx.Color(0x3b1d5e)
    }

    override fn update(dt: Float) { this.time += dt }

    override fn draw() {
        clear(0x171633)
        gfx.push()
        let size = 1 + 0.5 * sin(this.time * 2)
        gfx.transform(60, 100, 0, size, size)
        this.font.draw("Castrel", 0, -14, gfx.Color(0xffd166))
        gfx.pop()
    }
}

fn main() { run(Title(), 320, 180, "Title", 3) }
```

Scalable fonts can have an outline. Very thin strokes and sharp corners become slightly rounder.

## Bitmap fonts

`fonts.bitmap("arcade.fnt")` loads a font that was drawn as an image. It reads the BMFont format, as text or XML, and the images that it names. Use it like any other font. It looks best at its own size or a whole multiple of it.

To let the player type, see [text input](/guide/device#type-text). Menus take a font through their [theme](/guide/ui-layout#colors-and-fonts).

::: tip
Check the license of a font before you ship it. Many free fonts require their license file next to the game.
:::
