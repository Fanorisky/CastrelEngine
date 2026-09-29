# Data in interfaces

A page can read the data of your game by itself. You write an expression where a value belongs, and the page follows it. The [`panels`](/guide/ui-files) package needs version 1.2 for this.

## Show values

`assets/hud.ui`:

```xml
<column data="game">
    <label class:danger="{game.health < 20}">Health {game.health}</label>
    <progress value="{game.health / 100.0}"/>
    <slider bind="{game.music}"/>
    <button enabled="{game.gold >= 5}" on-click="{game.buy()}">Heal for 5</button>
    <label if="{game.health == 0}">Game over</label>
</column>
```

`src/hud.rook`:

```text
import panels as panels

@generate panels.page("hud.ui", "hud.style")
```

`data` on the first element names what the page gets, and `bind` hands it over:

```text
let page = hud.load()
hud.bind(page, this)
```

You never call the page again. It compares every value in each step, and only touches a control when its value changed.

The code between `{` and `}` is Rook. The compiler checks it and names the place in the file:

```text
assets/hud.ui:2:46: error: Game has no field 'helth'
```

While the game runs with `rook run --watch`, you can change expressions and add new ones without a restart.

## Where code can stand

| Place | Use |
| --- | --- |
| Text of a label, button, input, checkbox, heading or link | Mixes words and values: `{game.gold} of {game.most} gold` |
| `value`, `min`, `max`, `src`, `placeholder` and most other attributes | Follows the value |
| `bind="{game.music}"` | Works in both directions. The variable gets what the player enters |
| `class:danger="{...}"` | Adds the class `danger` while it is true |
| `if="{...}"` | The element takes no room while it is false |
| `visible="{...}"`, `enabled="{...}"` | Hides or locks it |
| `on-click`, `on-hold`, `on-change`, `on-submit` | Runs when the player does something |

`{` and `}` are optional where an attribute only takes code: `bind`, `if`, `class:`, `each` and `on-`.

## Repeat elements

`each` on a row, column, grid or panel repeats what is inside for every item:

```xml
<row each="skill, i in game.skills">
    <button on-click="{game.use(i)}">{skill.name}</button>
</row>
```

On a `<list>` it only makes elements for the rows on the screen, so it can hold many thousands of items:

```xml
<list each="item in game.bag" row-height="24" height="120">
    <row><label grow="1">{item.name}</label><label>x{item.count}</label></row>
</list>
```

## Templates

A template is an element of your own. Its parameters have types, and a value after `=` makes one optional. What stands inside of the element goes to `<slot/>`:

```xml
<template name="stat" title="String" value="Int" more="Int = 0">
    <row spread="between">
        <label>{title}</label>
        <label>{value}</label>
        <label if="{more > 0}">+{more}</label>
        <slot/>
    </row>
</template>
```

```xml
<stat title="Strength" value="{game.strength}" more="2"/>
```

Keep templates in a file of their own to use them in several pages: `panels.page("hud.ui", "hud.style", "parts.ui")`.

## Languages

The code can call your own functions. Give the data a method that translates, and all texts follow when the language changes:

```xml
<button>{game.tr("play")}</button>
```

The [Skins](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/skins) sample is a complete game screen that works this way.
