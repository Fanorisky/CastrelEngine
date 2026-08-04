# Filters and masks

A filter changes the finished picture of an object: it glows, throws a shadow or gets an outline. No shader of your own is needed.

<LiveSample id="filters" />

## On an object

`filters.show(node, list)` works for every [node](/guide/nodes) and includes its children. The filters run in order, each on the result of the one before.

```rook
import game
import game.filters as filters
import game.graphics as gfx

class Coin extends Node2D {
    override fn draw() { gfx.disk(0, 0, 18, gfx.Color(0xffc93c)) }
}

class Treasure extends App {
    var coin: Coin = Coin()
    var hit: Float = 0

    override fn init() { this.coin.position = Vec2(160, 90) }

    override fn update(dt: Float) {
        this.hit = max(0, this.hit - dt * 4)
        if pressed("space") { this.hit = 1 }
        filters.show(this.coin, [
            filters.tint(gfx.Color(0xffffff), this.hit),
            filters.outline(2, gfx.Color(0x3a2415)),
            filters.glow(12, gfx.Color(0xffc93c))
        ])
    }

    override fn draw() {
        clear(0x171633)
        this.coin.drawTree()
    }
}

fn main() { run(Treasure(), 320, 180, "Treasure", 3) }
```

Set the list once when it does not change. `filters.hide(node)` removes it.

| Filter | Effect |
| --- | --- |
| `blur(radius)` | Softens everything |
| `glow(radius, color, strength)` | Light around the shape |
| `shadow(x, y, radius, color)` | A soft shadow below it |
| `outline(width, color)` | A line around the shape |
| `displace(image, amount, size, scrollX, scrollY)` | Moves pixels by the red and green of an image, for water and heat |
| `mask(path)`, `maskImage(image, x, y, width, height)` | Keeps only what lies inside a shape or an image |
| `tint(color, amount)` | Mixes in one color, such as white after a hit |
| `hue(angle)`, `saturation(amount)`, `brightness(factor)`, `contrast(factor)`, `invert()` | Color changes |
| `matrix(rows)` | Any other color change, as four rows of five numbers |

Sizes are in units of the canvas, also when the object is scaled.

## On a part of the frame

Without nodes, put the drawing between `begin` and `end`:

```rook
import game
import game.filters as filters
import game.graphics as gfx

class Pause extends App {
    var stopped: Bool = false

    override fn update(dt: Float) { if pressed("space") { this.stopped = !this.stopped } }

    fn world() {
        for i in 0..8 { gfx.disk(30 + i * 38, 90 + sin(i) * 40, 16, gfx.Color(0x3fd0ff)) }
    }

    override fn draw() {
        clear(0x171633)
        if this.stopped {
            filters.begin([filters.blur(5), filters.brightness(0.6)])
            this.world()
            filters.end()
            text("PAUSED", 124, 82, 0xffffff, 2)
        } else { this.world() }
    }
}

fn main() { run(Pause(), 320, 180, "Pause", 3) }
```

## Masks

After a `gfx.push()`, `gfx.mask(path)` limits all drawing to a shape, with smooth edges, until the matching `gfx.pop()`. For rectangles, `gfx.clip` is faster.

```rook
import game
import game.graphics as gfx

class Keyhole extends App {
    override fn draw() {
        clear(0x000000)
        let hole = gfx.Path()
        hole.ellipse(mouseX(), mouseY(), 40, 40)
        gfx.push()
        gfx.mask(hole)
        rect(0, 0, 320, 180, 0x2c5f8a)
        rect(0, 120, 320, 60, 0x3c7a4a)
        gfx.pop()
    }
}

fn main() { run(Keyhole(), 320, 180, "Keyhole", 3) }
```

## Good to know

- Each filtered object is painted into a picture of its own first. A handful is fine on phones. For a hundred coins with a glow, put the glow into the image instead, or put one filter around all of them.
- Blur, glow and shadow cost more with a larger radius.
- 3D scenes and render targets cannot start inside a filter. For the whole screen, use [post effects](/guide/effects).
