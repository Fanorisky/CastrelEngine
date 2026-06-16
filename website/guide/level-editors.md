# Levels from Tiled and LDtk

Draw levels in [Tiled](https://www.mapeditor.org) or [LDtk](https://ldtk.io), two free map editors, and load the files with the `tilemaps` package.

```sh
rook add registry:tilemaps@1.0.0
```

## A map from Tiled

1. Create an orthogonal map and choose CSV as the tile layer format.
2. Paint a tile layer named `ground` and one named `walls`.
3. Add an object layer, and place a point with the class `spawn`.
4. Save the map as JSON in `assets/level1.tmj`, with an embedded tileset. Put the image of the tileset next to it.

```rook ignore
import game
import game.assets as assets
import game.tiles as tiles
import tilemaps

class Level extends App {
    var layers: [tiles.TileLayer] = []
    var hero: Vec2 = Vec2()

    override fn init() {
        match tilemaps.parseTiled(assets.readText("level1.tmj")) {
            Err(problem) => assert(false, problem)
            Ok(map) => {
                let set = map.tilesets[0]
                let look = tiles.TileSet(texture(set.image), map.tileWidth, map.tileHeight)
                for layer in map.layers {
                    let tileLayer = tiles.TileLayer(look, map.width, map.height)
                    tileLayer.load(layer.using(set))
                    this.layers.push(tileLayer)
                }
                for spawn in map.entities("spawn") { this.hero = Vec2(spawn.x, spawn.y) }
            }
        }
    }

    override fn draw() {
        clear(0)
        for layer in this.layers { layer.draw(Box(0, 0, 320, 180)) }
        circle(this.hero.x, this.hero.y, 6, 0xffc766)
    }
}

fn main() { run(Level(), 320, 180, "Level", 3) }
```

The graphics card draws a whole layer in one call, so big maps cost no more than small ones. See [tile maps](/guide/tiles) for collisions and changes while the game runs.

## A project from LDtk

`tilemaps.parseLdtk` returns a project with one map per level. The rest of the code stays the same.

- Keep all levels in one file, and do not turn on **Save levels to separate files**.
- An IntGrid layer named `Walls` adds an invisible layer `Walls.values` with the numbers from the editor. Use it for collisions.
- Auto layers can put several tiles into one cell. They then become several layers with the same name.

## Things in a level

Doors, coins and enemies are objects in Tiled and entities in LDtk. `map.entities("coin")` returns all of one kind. Custom values come along, so a designer can change a level without touching code.

```rook ignore
for door in map.entities("door") {
    this.doors.push(Door(door.x, door.y, door.properties.text("target", ""), door.properties.flag("locked", false)))
}
```

## Test every level

Levels break too. A test can load each one and check that it can be played.

```rook ignore
test "every level has a start" {
    window(64, 64, "Test", 1)
    for name in ["level1", "level2"] {
        match tilemaps.parseTiled(assets.readText(name + ".tmj")) {
            Ok(map) => assert(map.entities("spawn").length == 1, name)
            Err(problem) => assert(false, name + ": " + problem)
        }
    }
}
```

[Pathfinding](/guide/pathfinding) can also check that the exit can be reached. The [package page](https://github.com/Fanorisky/rook-tilemaps) has the full list of members and limits.
