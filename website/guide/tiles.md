# Tile maps

A tile map builds a level from small squares of one image. Castrel draws only the squares that are on screen, so levels can be large.

<LiveSample id="tile-map" />

## Fill a layer

A `TileSet` cuts an image into tiles. A `TileLayer` is a grid that stores one tile number per cell. Tiles are numbered from 1, left to right and row by row. 0 means empty.

```rook
import game
import game.tiles as tiles

class Level extends App {
    var ground: [tiles.TileLayer] = []
    var x: Float = 0

    override fn init() {
        let layer = tiles.TileLayer(tiles.TileSet(texture("tiles.png"), 16, 16), 60, 12)
        for col in 0..60 {
            layer.set(col, 10, 1 + col % 4)
            layer.set(col, 11, 5 + col % 4)
        }
        for col in 12..18 { layer.set(col, 6, 1 + col % 4) }
        this.ground = [layer]
    }

    override fn update(dt: Float) {
        if down("right") { this.x += 120 * dt }
        if down("left") { this.x -= 120 * dt }
        this.x = clamp(this.x, 0, 60 * 16 - 320)
    }

    override fn draw() {
        clear(0x3b3f7a)
        camera(this.x, 0)
        this.ground[0].draw(Box(this.x, 0, 320, 180))
        camera(0, 0)
    }
}

fn main() { run(Level(), 320, 180, "Tiles", 3) }
```

The box passed to `draw` is the visible part of the world.

## Read a level from text

Typing a level as text is quick and easy to change.

```rook
import game
import game.tiles as tiles

class Level extends App {
    var ground: [tiles.TileLayer] = []

    fn load(rows: [String]) -> tiles.TileLayer {
        let set = tiles.TileSet(texture("tiles.png"), 16, 16)
        let layer = tiles.TileLayer(set, rows[0].length, rows.length)
        for row in 0..rows.length {
            for col in 0..rows[row].length {
                let mark = substring(rows[row], col, 1)
                if mark == "#" { layer.set(col, row, 1) }
                if mark == "=" { layer.set(col, row, 5) }
            }
        }
        return layer
    }

    override fn init() {
        this.ground = [this.load([
            "....................",
            "............###.....",
            ".....###............",
            "....................",
            "####################",
            "===================="
        ])]
    }

    override fn draw() {
        clear(0x3b3f7a)
        this.ground[0].draw(Box(0, 0, 320, 180))
    }
}

fn main() { run(Level(), 320, 96, "Level", 3) }
```

## Layers

Give background, ground and foreground their own layer. `tiles.Map` draws several in order.

| Member of `TileLayer` | Meaning |
| --- | --- |
| `at(col, row)` | The tile in a cell. 0 outside the grid |
| `set(col, row, id)` | Change a cell |
| `fill(id)` | Change all cells |
| `load(ids)` | Replace all cells with a list, row by row. Fast for large maps |
| `offset` | Move the layer, in pixels |
| `opacity`, `visible` | Fade or hide the layer |
| `drawn` | How many cells the last `draw` painted |

## Edges that fit by themselves

`autotile` picks a tile based on the four neighbors. You paint ground anywhere, and corners and edges follow.

<LiveSample id="autotile" />

It adds up 1 for a filled cell above, 2 for the right, 4 below and 8 for the left. The sum, from 0 to 15, selects a tile from the list you pass. Call it for a changed cell and its neighbors, or for the whole layer after loading.

```rook
import game
import game.tiles as tiles

fn main() {
    window(64, 64, "Autotile", 1)
    let layer = tiles.TileLayer(tiles.TileSet(texture("tiles.png"), 16, 16), 4, 4)
    layer.set(1, 1, 1)
    layer.set(1, 2, 1)
    // Grass on top (1) unless something is above (5).
    let variants = [1, 5, 1, 5, 1, 5, 1, 5, 1, 5, 1, 5, 1, 5, 1, 5]
    for row in 0..4 { for col in 0..4 { layer.autotile(col, row, variants) } }
    assert(layer.at(1, 1) == 1 && layer.at(1, 2) == 5, "grass over soil")
}
```

## Walls and floors

A layer only draws. To stop the player at tiles, look up the cells the player touches. [Collisions](/guide/collisions#collide-with-tiles) shows how.

The smaller `TileMap` class in the `game` module combines square tiles from an array with ready-made `solid` and `collides` checks. [Moonkeep](/guide/example-games#moonkeep) uses it.
