# Interfaces from files

The package `panels` builds controls from a file, and reads their look from a style sheet. Both reload while the game runs, so you can design a menu without restarting.

```sh
rook add registry:panels
```

## Write the page

`assets/settings.ui`:

```xml
<panel id="page" class="card" anchor="0.5 0.5">
    <label>Settings</label>
    <row class="line">
        <label class="name">Music</label>
        <slider id="music" value="0.7" grow="1"/>
    </row>
    <checkbox id="shake" value="true">Shake the screen</checkbox>
    <button id="close" class="main">Close</button>
</panel>
```

`assets/settings.style`:

```css
.card { width: 90%; max-width: 300; padding: 12; spacing: 8; items-x: stretch; fill: #243047 }
.line { spacing: 8; items-y: center }
.name { min-width: 48 }
.main { fill: #2b7a64 }
```

## Show it

```text
import game
import game.ui as ui
import panels

class Game extends App {
    var root: ui.Root = ui.Root()

    override fn init() {
        let page = panels.load("settings.ui", ["settings.style"])
        page.onClick("close", fn(id: String) { page.visible = false })
        page.onChange("music", fn(value: String) { print("music ${value}") })
        this.root.add(page)
        print(page.number("music"))
    }

    override fn update(dt: Float) {
        this.root.place(0, 0, canvasWidth(), canvasHeight())
        this.root.update()
    }
    override fn draw() { clear(0x121827); this.root.draw() }
}

fn main() { run(Game(), 480, 270, "Settings", 2) }
```

Start the game with `rook run . --watch` and save one of the files. The controls are made again, and keep what the player entered. If a file has a mistake, the game prints it with the line and keeps the last version.

| Method of a page | Use |
| --- | --- |
| `onClick(id, run)`, `onChange(id, run)` | React to a control. They still hold after a reload |
| `value(id)`, `number(id)`, `checked(id)`, `set(id, value)` | Read and change values |
| `find(id)` | The control itself, for example to hide it or give it the focus. A reload replaces it |
| `built` | A signal for work that has to follow each reload |
| `element(tag, make)` | Adds a tag for a control of your own |

## Elements

| Element | Attributes |
| --- | --- |
| `row`, `column`, `panel` | `panel` is a column with a background |
| `grid` | `columns` |
| `scroll` | Scrolls its children. Give it a `width` and `height` |
| `label`, `button` | The text goes inside. A label breaks lines with `wrap="true"` |
| `slider` | `min`, `max`, `step`, `value` |
| `checkbox`, `progress` | `value` |
| `input`, `area` | `placeholder`, and the first text inside |
| `tabs`, `dropdown` | An `<item>` for each choice, and `value` as the number of the first choice |
| `image` | `src`, and `part` with `x y width height` |
| `space` | `width`, `height` or `grow` |

## Properties

A property can stand in a style sheet or on an element. An element's own value wins, then rules for an `#id`, a `.class` and a type. A rule names one of these, or several with commas between them.

| Property | Value |
| --- | --- |
| `width`, `height` | Pixels, or a part such as `50%` |
| `min-width`, `max-width`, `min-height`, `max-height` | Pixels |
| `grow` | The weight for room that is left |
| `padding` | One number, two for top and side, or four from the top clockwise |
| `spacing`, `wraps`, `spread`, `items-x`, `items-y` | As in [Sizes that adapt](/guide/ui-layout#sizes-that-adapt) |
| `align-x`, `align-y` | `start`, `center`, `end` or `stretch` |
| `fill`, `color` | A color such as `#243047` |
| `radius` | Roundness of corners |
| `anchor` | Two or four numbers, as in [Anchors](/guide/ui-layout#anchors) |
| `visible`, `enabled` | `true` or `false` |
