# Style sheets

A `.style` file says how the elements of a [page](/guide/ui-files) look and move. The compiler checks it together with the page, and the game reads it again when you save it.

## Choose elements

```css
.card button { radius: 6 }
.card > label.title:hover { color: #ffffff }
.slot:not(.empty):press, #close { scale: 0.95 }
```

| Part | Fits |
| --- | --- |
| `button`, `.main`, `#close`, `*` | A type, a class, an ID, everything. They can be joined, as in `button.main` |
| `.card label` | A label somewhere inside of a card |
| `.card > label` | A label directly in a card |
| `:hover`, `:press`, `:focus`, `:disabled`, `:checked` | A state. Several can be joined |
| `:first-child`, `:last-child`, `:odd`, `:even` | The place among its neighbors, also in lists |
| `:not(.empty)` | Everything else |

If several rules set the same property, an ID counts more than classes and states, and those count more than a type. Between equals the later rule wins. `!important` after a value beats everything else.

## Write less

```css
$gap: 6;
$gold: #efbd74;

@mixin plate($tone, $pad: 8) {
    fill: $tone;
    padding: $pad $pad * 2;
    &:hover { fill: lighten($tone, 10%) }
}

.card {
    spacing: $gap;
    .title { color: $gold }
    &.wide { width: 100% - 40% }
}
.main { @include plate(#2b7a64) }
```

Blocks can stand inside of blocks, and `&` is the element around it. Numbers can be computed with `+ - * /`, `min()` and `max()`, colors with `lighten`, `darken`, `mix` and `alpha`.

## Move

```css
button { transition: scale 120ms ease-out, fill 200ms }
button:hover { scale: 1.05; fill: #48b090 }

.note { animation: slide 260ms back }
@keyframes slide {
    from { offset: 60 0; opacity: 0 }
    to { offset: 0 0; opacity: 1 }
}
```

A curve is `ease`, `linear`, `ease-in`, `ease-out`, `ease-in-out`, `back`, `elastic`, `bounce`, `steps(4)` or `cubic-bezier(0.2, 0, 0, 1)`. An animation can take a delay, a number of times or `infinite`, and `alternate`. Set `page.calm` to `true` for players who do not like movement.

## Screens

```css
@media (max-width: 400) and (touch), (orientation: portrait) {
    .side { visible: false }
    $gap: 3;
}
```

The conditions are `min-width`, `max-width`, `min-height`, `max-height`, `min-aspect`, `max-aspect`, `orientation`, `touch` and `calm`. `not` turns one around.

## Properties for the look

[Interfaces from files](/guide/ui-files#properties) lists the properties for sizes and places.

| Property | Value |
| --- | --- |
| `fill`, `color`, `accent`, `field` | Colors such as `#243047` or `rgba(0, 0, 0, 0.5)` |
| `gradient` | Two or more colors from the top, and an angle such as `90deg` |
| `image` | `"frame.png" 12` keeps edges of 12 pixels and stretches the rest. A part such as `50%` at the end makes the edges smaller |
| `border`, `border-width`, `border-color` | `1 #ffffff`. A width can have four sides |
| `radius`, `shadow` | `6`, and `0 2 6 #000000` for x, y, blur and color |
| `font`, `letter-spacing` | `"inter.ttf" 14`, also for everything inside |
| `text-align`, `text-shadow`, `text-outline` | `center`, `1 1 #000000`, `1 #000000` |
| `opacity`, `scale`, `rotation`, `offset`, `pivot` | Change the picture of an element with everything inside, but not its room |
| `filter` | `blur(4)`, `glow(4, #fff)`, `shadow(0, 2, 4, #000)`, `outline(1, #000)`, `brightness(1.2)`, `contrast(1.2)`, `saturation(0)`, `invert()`, `tint(#f00, 0.5)`, `hue(90deg)` |
| `cursor` | `"hand.png" 4 2` with the point that touches |
| `click-sound`, `hover-sound` | `"click.wav"` |

## Change the look from the program

```text
hud.healthClass(page, hud.classDanger(), true)
hud.foePlay(page, hud.motionHit())
page.setVariable(hud.styleGold(), "#ffffff")
page.wear(["base.style", "scifi.style"])
```

`healthClass` and `foePlay` exist for each ID. The names of classes, variables and animations come from the style sheet, so a wrong one is an error of the compiler. `wear` changes all sheets at once. Name such a sheet with `@generate panels.styles("scifi.style")` to check it too.
