# Interfaces from files

The package `panels` builds controls from a file, and reads their look from a style sheet. Both reload while the game runs, so you can design a menu without restarting.

```sh
rook add registry:panels
```

::: info
This page describes version 1.2 of `panels`, which needs Rook 0.5 and the next version of Castrel.
:::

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

One module per page writes its type. `src/settings.rook`:

```text
import panels as panels

@generate panels.page("settings.ui", "settings.style")
```

`src/main.rook`:

```text
import game
import game.ui as ui
import settings as settings

class Game extends App {
    var root: ui.Root = ui.Root()
    var page: settings.Page = settings.load()

    override fn init() {
        settings.onClose(this.page, fn() { this.page.visible = false })
        settings.onMusic(this.page, fn(value: Float) { print("music ${value}") })
        settings.musicSlider(this.page).value = 0.5
        this.root.add(this.page)
    }

    override fn update(dt: Float) { this.root.fill(); this.root.update() }
    override fn draw() { clear(0x121827); this.root.draw() }
}

fn main() { run(Game(), 480, 270, "Settings", 2) }
```

Every `id` gets names in the program. An ID that the file does not have is an error of the compiler, and so is a page of another file.

| For | You get |
| --- | --- |
| `<slider id="music">` | `musicSlider(page)`, and `onMusic(page, run)` with a `Float` |
| `<button id="close">` | `closeButton(page)`, and `onClose(page, run)` |
| `<checkbox id="shake">`, `<switch>` | `shakeCheckbox(page)`, and `onShake` with a `Bool` |
| `<input id="full-name">` | `fullNameInput(page)`, and `onFullName` with a `String` |
| `<tabs>`, `<dropdown>`, `<radio>` | The number of the choice |
| `<row>`, `<column>`, `<panel>`, `<grid>`, `<scroll>` | A name that ends in `Box` |

## Mistakes and reloads

The compiler checks elements, attributes, values and IDs, and names the place:

```text
assets/settings.ui:7:17: error: <slider> has no valeu
assets/settings.ui:5:16: error: no rule is for the class lin
assets/settings.style:4:1: warning: this rule fits no element
```

The warning stays quiet when your program mentions the class, because it may add it later.

Start the game with `rook run . --watch` and save one of the files. The controls are made again, and keep what the player entered. You can add an ID and use it in the program without a restart. If a file has a mistake, the game keeps the last version.

### Look inside

Press **F12** while the game runs with `--watch` and point at something. A panel shows the element with its size, its margin and padding, and every rule that holds, with the file and the line. Values that lost against a stronger rule are crossed out. The mouse wheel goes to the elements around it. Press F12 again to hold the element. Then a tree of the page appears, where Page Up and Page Down go to the element before or after. Press it once more to finish. A finished game does not have this panel.

## Lists, trees and tables

The element inside of a `<list>` is made for each visible row:

```xml
<list id="items" row-height="24" height="120">
    <row spacing="6" items-y="center">
        <label id="name" grow="1"/>
        <button id="drop">Drop</button>
    </row>
</list>
```

```text
bag.itemsList(page).count = 1000
bag.onItemsRow(page, fn(row: panels.Row, index: Int) {
    bag.itemsNameLabel(row).value = names[index]
})
bag.onItems(page, fn(index: Int) { print("chose ${index}") })
bag.onItemsDrop(page, fn(index: Int) { print("drop ${index}") })
```

`<tree id="files">` gives `filesTree(page)` for its `nodes`, and `onFiles` with the chosen `data.TreeNode`. A `<table id="scores">` has an `<item>` for each column, with `width`, `grow` and `right`. `onScoresCell(page, fn(row: Int, column: Int) -> String)` fills it.

## Without generated names

`panels.load("settings.ui", ["settings.style"])` reads a page by its path, for files that are chosen while the game runs. Controls are then found by their ID as text. These methods work on every page:

| Method of a page | Use |
| --- | --- |
| `onClick(id, run)`, `onChange(id, run)` | React to a control. They still hold after a reload |
| `value(id)`, `number(id)`, `checked(id)`, `set(id, value)` | Read and change values |
| `find(id)` | The control itself, for example to hide it or give it the focus. A reload replaces it |
| `built` | A signal for work that has to follow each reload |
| `element(tag, make)` | Adds a tag for a control of your own. Name it for the compiler on the first element of the file: `<column tags="stars, hearts">` |
| `setClass(id, name, on)`, `play(id, name)`, `setVariable(name, value)`, `wear(styles)` | Change the look, see [Style sheets](/guide/ui-styles#change-the-look-from-the-program) |

## Elements

| Element | Attributes |
| --- | --- |
| `row`, `column`, `panel` | `panel` is a column with a background |
| `grid` | `columns` |
| `scroll` | Scrolls its children. Give it a `width` and `height`. `horizontal`, `bounce`, `snap` |
| `label`, `button` | The text goes inside. A label breaks lines with `wrap="true"` |
| `slider` | `min`, `max`, `step`, `value` |
| `number` | `min`, `max`, `step`, `decimals`, `value` |
| `checkbox`, `switch`, `progress` | `value` |
| `color` | `value` such as `#243047` |
| `input`, `area` | `placeholder`, and the first text inside |
| `tabs`, `dropdown`, `radio` | An `<item>` for each choice, and `value` as the number of the first choice. `floating` for a dropdown |
| `list` | One element for its rows, `row-height`, `columns`, `column-width`, `bounce` |
| `tree`, `table` | `row-height` |
| `split` | Two elements, `position`, `least`, `vertical` |
| `image` | `src`, and `part` with `x y width height` |
| `space` | `width`, `height` or `grow` |
| `heading`, `link` | The text goes inside. `url` for a link |
| `card`, `frame` | A box with a `title` |
| `tab-view` | A `<page title="...">` for each tab, which gets a cross with `closable="true"`, and `value` as the number of the first one |
| `accordion` | A `<section title="..." open="true">` for each part. `several` lets more than one stay open |
| `desk` | Holds `<window>`, over its other elements. A window has `title`, `x`, `y`, `open`, `modal`, `closable`, `minimizable`, `maximizable`, `resizable`, `movable`, `foldable` and `icon` |
| `side-bar` | `side`, `size`, `open`. Write it last, so that it covers the page |
| `form` | `label-width`, `on-submit`, and a `<field>` for each control. A button with `submit="true"` sends it |
| `field` | One control, `label`, and what it needs: `required`, `email`, `pattern`, `least` and `most` letters, `min`, `max`, with your own `message` |
| `range` | `min`, `max`, `step`, `low`, `high` |
| `stepper`, `toggle-group` | An `<item>` for each choice, and `value`. `several` for a group |
| `tag-list` | `value` with commas, `most` |
| `calendar`, `date` | `value` such as `2026-12-29` |
| `meter`, `cooldown` | See [Windows, forms and game controls](/guide/ui-parts#game-controls). `label` for a meter. `seconds`, `uses`, `src`, `part` for a cooldown |

`slider` and `progress` stand upright with `vertical="true"`.

## Properties

A property can stand in a style sheet or on an element, where it wins against all rules without `!important`. [Style sheets](/guide/ui-styles) explains rules and lists the properties for the look.

| Property | Value |
| --- | --- |
| `width`, `height` | Pixels, or a part such as `50%` |
| `min-width`, `max-width`, `min-height`, `max-height` | Pixels |
| `grow` | The weight for room that is left |
| `padding` | One number, two for top and side, or four from the top clockwise |
| `stack-below` | A row becomes a column when it is narrower |
| `spacing`, `wraps`, `spread`, `items-x`, `items-y` | As in [Sizes that adapt](/guide/ui-layout#sizes-that-adapt) |
| `align-x`, `align-y` | `start`, `center`, `end` or `stretch` |
| `margin` | Room around it, written like `padding` |
| `anchor` | Two or four numbers, as in [Anchors](/guide/ui-layout#anchors) |
| `visible`, `enabled`, `draggable` | `true` or `false` |

Continue with [data in interfaces](/guide/ui-data).
