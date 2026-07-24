# Sprites

A sprite is a piece of an image that you place on the canvas. Several pieces usually share one image file, called a sheet or atlas.

<LiveSample id="sprites" />

## Draw part of an image

`texture` loads an image and returns a number that stands for it. `blit` copies a rectangle from it.

```rook
import game

class Game extends App {
    var sheet: Int = 0

    override fn init() { this.sheet = texture("sprites.png") }

    override fn draw() {
        clear(0x2b2352)
        blit(this.sheet, 0, 0, 24, 24, 40, 80, 1, false)
        blit(this.sheet, 24, 0, 24, 24, 100, 68, 2, false)
        blit(this.sheet, 0, 0, 24, 24, 180, 68, 2, true)
    }
}

fn main() { run(Game(), 320, 180, "Blit", 3) }
```

The arguments are the image, the source rectangle (`x`, `y`, `width`, `height`), the target position, a whole-number scale from 1 to 32, and whether to mirror left and right.

## Aseprite files

`texture("hero.aseprite")` loads the file of the Aseprite editor without an export. Castrel joins the visible layers, and [hot reload](/guide/debugging) shows the picture again after you save. Several frames lie side by side in `ceil(sqrt(count))` columns: nine frames give three rows of three, and frame 4 is in the middle.

Layers need the blend mode *Normal*. Tilemap layers and other blend modes stop with an error that names the layer. The [sheets package](/guide/animation#clips-from-a-file) reads the tags and slices of the same file.

## A simple animated sprite

`Sprite` remembers its position and plays frames that lie side by side in one row of the sheet.

```rook
import game

class Runner extends App {
    var hero: Sprite = Sprite(0, 24, 24)

    override fn init() {
        this.hero = Sprite(texture("sprites.png"), 24, 24, 148, 78)
        this.hero.scale = 2
        this.hero.animate(0, 4, 10)
    }

    override fn update(dt: Float) {
        if down("left") { this.hero.flipped = true }
        if down("right") { this.hero.flipped = false }
        this.hero.update(dt)
    }

    override fn draw() {
        clear(0x2b2352)
        this.hero.draw()
    }
}

fn main() { run(Runner(), 320, 180, "Runner", 3) }
```

`Sprite(image, width, height, x, y)` sets the size of one frame. `animate(row, count, fps)` chooses the animation and starts it from the first frame, so call it only when the animation changes. `bounds()` returns a `Box` for [collisions](/guide/collisions).

## Named regions

An `Atlas` gives the pieces of a sheet a name, so the numbers are in one place.

```rook
import game
import game.graphics as gfx
import game.sprites as sprites

class Items extends App {
    var gem: [sprites.Region] = []

    override fn init() {
        let atlas = sprites.Atlas(texture("sprites.png"))
        atlas.define("gem", 0, 24, 24, 24)
        this.gem = [atlas.get("gem")]
    }

    override fn draw() {
        clear(0x2b2352)
        let gem = this.gem[0]
        gem.draw(40, 78)
        gem.stretch(100, 60, 60, 60, gfx.Color(0xffffff))
        gem.stretch(200, 60, 60, 60, gfx.Color(0xff8080, 0.5))
    }
}

fn main() { run(Items(), 320, 180, "Atlas", 3) }
```

Some tools cut off the empty edges of each picture. Tell the region where it was with `Region(image, x, y, width, height, left, top, fullWidth, fullHeight)`. It then draws as if the edges were still there.

`stretch` draws a region at any size and multiplies its pixels with a color. White leaves them as they are.

## Sprites in a scene graph

`Sprite2D` is a [node](/guide/nodes) that shows a region. It adds rotation, free scaling, tinting and a pivot.

```rook
import game
import game.sprites as sprites

class Spin extends App {
    var root: Node2D = Node2D()

    override fn init() {
        let gem = sprites.Sprite2D(sprites.Region(texture("sprites.png"), 0, 24, 24, 24))
        gem.pivot = Vec2(0.5, 0.5)
        gem.position = Vec2(160, 90)
        gem.scale = Vec2(3, 3)
        this.root.addChild(gem)
    }

    override fn update(dt: Float) { this.root.childAt(0).rotation += dt }
    override fn draw() {
        clear(0x2b2352)
        this.root.drawTree()
    }
}

fn main() { run(Spin(), 320, 180, "Pivot", 3) }
```

The pivot is the point that the sprite turns around and that lies at its position. It is a fraction of the size. (0, 0) is the top-left corner, (0.5, 0.5) the center and (0.5, 1) the middle of the feet.

| Field | Meaning |
| --- | --- |
| `region` | The piece of the image to show |
| `pivot` | The anchor, from 0 to 1 in each direction |
| `tint` | A color with alpha to multiply with |
| `flipX`, `flipY` | Mirror the image |

## Thousands of sprites

A `SpriteBatch` holds sprites of one image as plain numbers and draws them with one call. It takes much less time than a node for each sprite. A sprite is known by the index that `add` returns.

```rook
import game
import game.sprites as sprites

class Swarm extends App {
    var coins: [sprites.SpriteBatch] = []

    override fn init() {
        let batch = sprites.SpriteBatch(texture("tiles.png"))
        batch.region(0, 0, 16, 16)
        for i in 0..2000 { batch.add(random() * 320, random() * 180) }
        this.coins = [batch]
    }

    override fn update(dt: Float) {
        let batch = this.coins[0]
        for i in 0..batch.count() {
            batch.place(i, batch.x(i), batch.y(i) + 40 * dt)
            if batch.y(i) > 190 { batch.place(i, batch.x(i), -10) }
            batch.rotate(i, frame() * 0.02)
        }
    }

    override fn draw() {
        clear(0x2b2352)
        this.coins[0].draw()
    }
}

fn main() { run(Swarm(), 320, 180, "Swarm", 3) }
```

| Call | Effect |
| --- | --- |
| `region(x, y, width, height)` | Name a piece of the image by the index it returns. Without one, sprites show the whole image |
| `add(x, y, region)` | Add a sprite. The region is 0 when left out |
| `place`, `rotate`, `scale`, `tint`, `show` | Change one sprite. `show` selects its region |
| `remove(sprite)` | Remove a sprite. The last one takes its index |
| `clear()` | Remove all sprites |

`pivot` holds for the whole batch and starts at the center.

## Panels that stretch

`NineSlice` draws a frame at any size without distorting its corners. The numbers are the border widths in the image.

```rook
import game
import game.sprites as sprites

class Frames extends App {
    var frame: [sprites.NineSlice] = []

    override fn init() {
        let region = sprites.Region(texture("tiles.png"), 0, 0, 16, 16)
        this.frame = [sprites.NineSlice(region, 4, 4, 4, 4)]
    }

    override fn draw() {
        clear(0x2b2352)
        this.frame[0].draw(20, 20, 60, 40)
        this.frame[0].draw(100, 20, 200, 120)
    }
}

fn main() { run(Frames(), 320, 180, "Nine-slice", 3) }
```

The order is left, top, right, bottom. The target must be at least as large as the borders together.

Next: play [named animation clips](/guide/animation).
