# Collisions

Most 2D games get far with boxes, circles and tiles. This page shows the checks and how to stop at walls.

<LiveSample id="collisions" />

## Do two things touch?

```rook
import game

fn circlesTouch(a: Vec2, radiusA: Float, b: Vec2, radiusB: Float) -> Bool {
    return (a - b).length() < radiusA + radiusB
}

fn main() {
    let player = Box(10, 10, 16, 16)
    let coin = Box(20, 20, 8, 8)
    assert(player.overlaps(coin), "collected")
    assert(player.contains(12, 12), "a point inside")
    assert(circlesTouch(Vec2(0, 0), 10, Vec2(15, 0), 10), "bump")
}
```

`Box(x, y, w, h)` starts at its top-left corner. Boxes that only share an edge do not overlap, so a player can stand exactly on a floor. A box with zero or negative width or height overlaps nothing, even inside a solid tile.

Make the box a little smaller than the picture. Hits then feel fair.

## Stop at walls

Move along one axis, check, and move back to the wall if needed. Then do the same for the other axis. The player slides along walls and does not get stuck in corners.

```rook
import game

class Room extends App {
    var walls: [Box] = [Box(0, 160, 320, 20), Box(90, 130, 60, 30), Box(200, 100, 70, 12)]
    var body: Box = Box(20, 100, 12, 18)
    var fall: Float = 0
    var grounded: Bool = false

    fn moveX(amount: Float) {
        this.body.x += amount
        for wall in this.walls {
            if !this.body.overlaps(wall) { continue }
            if amount > 0 { this.body.x = wall.x - this.body.w }
            else { this.body.x = wall.x + wall.w }
        }
    }

    fn moveY(amount: Float) {
        this.body.y += amount
        this.grounded = false
        for wall in this.walls {
            if !this.body.overlaps(wall) { continue }
            if amount > 0 { this.body.y = wall.y - this.body.h; this.grounded = true }
            else { this.body.y = wall.y + wall.h }
            this.fall = 0
        }
    }

    override fn update(dt: Float) {
        if down("left") { this.moveX(-110 * dt) }
        if down("right") { this.moveX(110 * dt) }
        if pressed("space") && this.grounded { this.fall = -260 }
        this.fall = min(400, this.fall + 700 * dt)
        this.moveY(this.fall * dt)
    }

    override fn draw() {
        clear(0x22332f)
        for wall in this.walls { rect(wall.x, wall.y, wall.w, wall.h, 0x6fd3a8) }
        rect(this.body.x, this.body.y, this.body.w, this.body.h, 0xffc766)
    }
}

fn main() { run(Room(), 320, 180, "Room", 3) }
```

Limiting the fall speed matters. If an object moves farther in one step than a wall is thick, it can pass through. At 60 steps per second, 400 pixels per second is less than 7 pixels per step.

## Collide with tiles

With a [tile layer](/guide/tiles), check only the cells under the box. This assumes that the layer has no `offset`.

```rook
import game
import game.tiles as tiles

fn blocked(layer: tiles.TileLayer, body: Box) -> Bool {
    let w = layer.tiles.width
    let h = layer.tiles.height
    for row in int(floor(body.y / h))..int(ceil((body.y + body.h) / h)) {
        for col in int(floor(body.x / w))..int(ceil((body.x + body.w) / w)) {
            if layer.at(col, row) > 0 { return true }
        }
    }
    return false
}

fn main() {
    window(64, 64, "Tiles", 1)
    let layer = tiles.TileLayer(tiles.TileSet(texture("tiles.png"), 16, 16), 10, 10)
    layer.set(2, 3, 1)
    assert(blocked(layer, Box(30, 40, 12, 12)), "inside the tile")
    assert(!blocked(layer, Box(32, 36, 12, 12)), "standing on it")
}
```

Use `blocked` in place of the loop over `walls`. After a hit while falling, snap to the tile's edge with `floor((body.y + body.h) / h) * h - body.h`, where `h` is the tile height.

## See the boxes

`debug.bounds` draws the outline of a box over your graphics.

```rook
import game
import game.debug as debug

class Check extends App {
    override fn draw() {
        clear(0x22332f)
        debug.bounds(Box(100, 60, 40, 60), 0xff5d73)
    }
}

fn main() { run(Check(), 320, 180, "Boxes", 3) }
```

## Rigid bodies

Stacks, joints and rolling need a physics engine. Castrel has none built in, but the Box2D [plugin](/guide/plugins) works with it. The Pinfall example uses it for falling marbles.
