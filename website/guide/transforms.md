# Transforms, clipping and blending

`game.graphics` can move, turn, scale, cut off and blend whatever you draw. Changes are kept on a stack. `push` saves the current settings and `pop` brings them back.

## Move, turn and scale

`transform(x, y, angle, scaleX, scaleY)` starts a new coordinate system. Until the matching `pop`, the point (0, 0) is at (x, y).

```rook
import game
import game.graphics as gfx

class Windmill extends App {
    var angle: Float = 0

    override fn update(dt: Float) { this.angle += dt }

    override fn draw() {
        clear(0x7fb8d8)
        rect(152, 90, 16, 80, 0xf6ecd8)
        for i in 0..4 {
            gfx.transform(160, 90, this.angle + i * 1.5708, 1, 1)
            rect(6, -5, 56, 10, 0xffffff)
            gfx.pop()
        }
        circle(160, 90, 7, 0x8a4b3a)
    }
}

fn main() { run(Windmill(), 320, 180, "Windmill", 3) }
```

Transforms nest. A second `transform` inside the first is relative to it. For objects that stay around, the [scene graph](/guide/nodes) does this for you.

## Fade a group

`opacity` sets the strength of everything that follows, including images and text.

```rook
import game
import game.graphics as gfx

class Fade extends App {
    var time: Float = 0

    override fn update(dt: Float) { this.time += dt }

    override fn draw() {
        clear(0x171633)
        gfx.push()
        gfx.opacity(0.5 + sin(this.time * 2) * 0.5)
        rect(90, 70, 140, 40, 0x8d6bff)
        text("HELLO", 131, 84, 0xffffff, 2)
        gfx.pop()
    }
}

fn main() { run(Fade(), 320, 180, "Fade", 3) }
```

A nested `opacity` replaces the outer value and is not multiplied with it.

## Cut off a region

`clip(x, y, width, height)` limits drawing to a rectangle. Call `push` before it and `pop` to end it. Use it for scrolling lists, minimaps and split screens. Its rectangle counts from the corner of the canvas and ignores transforms.

`view(x, y, zoom)` shows a whole picture at another place and size, for example a menu inside of an editor. It is a transform that clips follow, and ends with `pop`.

<LiveSample id="clipping" />

The rectangle is in canvas pixels and ignores the camera and transforms. A clip inside another clip keeps only the part they share. `clear` ignores the clip, so fill a region with `rect` instead.

## Blend modes

<LiveSample id="blending" />

| Mode | Effect | Good for |
| --- | --- | --- |
| `gfx.ALPHA` | The normal mode. Transparent parts show what is below | Most drawing |
| `gfx.ADD` | Adds light. Overlaps get brighter | Fire, lasers, glow |
| `gfx.MULTIPLY` | Darkens what is below | Shadows, tinted glass |
| `gfx.OPAQUE` | Ignores transparency | Solid copies |
| `gfx.SCREEN` | Brightens softly and never burns out | Fog, reflections, soft light |
| `gfx.LIGHTEN` | Keeps the brighter of both colors | Overlapping glows |
| `gfx.DARKEN` | Keeps the darker of both colors | Overlapping shadows |
| `gfx.SUBTRACT` | Takes the color away | Dark magic, inverted light |
| `gfx.ERASE` | Removes what is below | Holes in a [render target](/guide/effects). Turns the canvas black |

```rook
import game
import game.graphics as gfx

class Glow extends App {
    override fn draw() {
        clear(0x171327)
        gfx.push()
        gfx.blend(gfx.ADD)
        for i in 0..6 { gfx.disk(110 + i * 20, 90, 24, gfx.Color(0xff7a30, 0.35)) }
        gfx.pop()
    }
}

fn main() { run(Glow(), 320, 180, "Glow", 3) }
```

Blend modes affect the shapes of `game.graphics`, [sprites](/guide/sprites) and [particles](/guide/particles). Plain functions such as `rect` follow them inside `push` and `pop`.

::: tip
Every `push` and `transform` needs one `pop`. A missing `pop` moves the rest of the picture, and an extra one stops the game with `unbalanced canvas pop`.
:::
