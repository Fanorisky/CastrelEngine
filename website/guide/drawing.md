# Drawing

The basic drawing functions need no import and no setup. Draw in `draw()`, from back to front. Later shapes cover earlier ones.

<LiveSample id="shapes" />

## Shapes

```rook
import game

class Scene2D extends App {
    override fn draw() {
        clear(0x2b2352)
        circle(244, 52, 26, 0xffe2a8)
        rect(0, 136, 320, 44, 0x17122e)
        line(0, 136, 320, 136, 0x4bd0a0)
        for i in 0..20 { pixel(i * 16 + 5, i * 37 % 90, 0xffffff) }
        text("A QUIET NIGHT", 82, 150, 0xcfc4f2, 2)
    }
}

fn main() { run(Scene2D(), 320, 180, "Shapes", 3) }
```

| Function | Draws |
| --- | --- |
| `clear(rgb)` | The whole canvas in one color |
| `rect(x, y, w, h, rgb)` | A filled rectangle from its top-left corner |
| `circle(x, y, radius, rgb)` | A filled circle around its center |
| `line(x1, y1, x2, y2, rgb)` | A line one pixel thick |
| `pixel(x, y, rgb)` | One pixel |
| `text(label, x, y, rgb, scale)` | Small built-in capitals, digits and punctuation |
| `blit(image, sx, sy, w, h, x, y, scale, flip)` | Part of an [image](/guide/sprites) |

The point (0, 0) is the top-left corner of the canvas. X grows to the right and Y grows downwards. Colors are written as `0xRRGGBB`, so `0xff0000` is red.

The built-in letters are 5 by 7 pixels and advance by 6 pixels, times the scale. To center a label, start at `160 - label.length * 3 * scale` on a canvas 320 wide. Use a [font file](/guide/text) for lowercase letters and accents.

## Transparency and smooth shapes

`game.graphics` has more shapes. They take a `Color`, which adds an alpha value from 0 (invisible) to 1 (solid).

```rook
import game
import game.graphics as gfx

class Panel extends App {
    override fn draw() {
        clear(0x1f6f78)
        gfx.disk(100, 80, 40, gfx.Color(0xffd27a, 0.6))
        gfx.disk(135, 80, 40, gfx.Color(0xff5d73, 0.6))
        gfx.roundedRect(190, 40, 100, 60, 12, gfx.Color(0x101a24, 0.8))
        gfx.thickLine(20, 150, 300, 130, 5, gfx.Color(0xffffff))
        gfx.polygon([Vec2(230, 55), Vec2(260, 70), Vec2(230, 85)], gfx.Color(0xffffff))
    }
}

fn main() { run(Panel(), 320, 180, "Panel", 3) }
```

| Function | Draws |
| --- | --- |
| `rectangle(x, y, w, h, color)` | A rectangle |
| `roundedRect(x, y, w, h, radius, color)` | A rectangle with round corners |
| `disk(x, y, radius, color)` | A circle |
| `thickLine(x1, y1, x2, y2, thickness, color)` | A line of any thickness |
| `polygon(points, color)` | A filled shape with 3 to 1024 corners. Its edges may not cross |

`Color.mix(other, amount)` blends two colors. `gfx.rgba(red, green, blue, alpha)` builds one from red, green and blue between 0 and 255 and alpha between 0 and 1.

## Pixels and fractions

`rect`, `circle`, `line`, `pixel` and `blit` round positions to whole pixels, which keeps pixel art sharp. The shapes in `game.graphics` keep fractions. Inside a [transform](/guide/transforms), everything keeps fractions.
