# Pathfinding

The `grid` package answers two questions for games on square cells: how do I get there, and can I see it?

```sh
rook add registry:grid@1.0.0
```

## One enemy, one target

```rook ignore
import grid

fn main() {
    let level = grid.parse([
        "........",
        ".######.",
        "........"
    ])
    let path = level.path(grid.Cell(1, 0), grid.Cell(1, 2))
    for step in path { print("${step.x}, ${step.y}") }
    assert(path.length > 0, "a way exists")
}
```

`path` returns every cell from the start to the goal, or an empty array when there is no way. Pass `true` as the third argument for diagonal steps, which never cut the corner of a wall. A cell can also be slow: `level.set(x, y, 5)` makes it five times as expensive, for example for mud.

Move toward the center of the next cell, and drop it from the list when you are there.

```rook ignore
fn walk(dt: Float) {
    if this.path.length == 0 { return }
    let goal = Vec2(this.path[0].x * 16 + 8, this.path[0].y * 16 + 8)
    this.place = math.approach(this.place, goal, 50 * dt)
    if this.place.x == goal.x && this.place.y == goal.y { this.path.remove(0) }
}
```

Search again only when the goal has moved to another cell, or a few times per second.

## A crowd, one target

A hundred enemies that chase the same player do not need a hundred searches. One flow field knows the next step from every cell.

```rook ignore
let field = level.flow([playerCell])
for enemy in enemies { enemy.goal = field.next(enemy.cell) }
```

`field.distance(cell)` tells how far it is. Enemies that flee go to the neighbor with the largest distance.

## Line of sight

```rook ignore
if level.sees(guardCell, playerCell) { guard.alarm() }
```

`raycast(x, y, directionX, directionY, maxDistance)` returns the first wall on a line and the distance to it, for lasers and bullets. One cell is one unit.

## Cost

Both searches take longer on larger grids. A field of 60 by 34 cells takes about 3 ms in the interpreter, and less with the compiler that games normally use. Spread the work of many enemies over several steps, or use one flow field.

The ghosts of [Night Market](/guide/example-games#night-market) find their way with this package, on the server and in the game.
