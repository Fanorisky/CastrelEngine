# Scene graph

A `Node2D` has a position, rotation and scale, and can have children that follow it. Use nodes for things made of parts, such as a tank with a turret or a planet with moons.

<LiveSample id="scene-graph" />

## Build a tree

```rook
import game

class Arm extends Node2D {
    var length: Float = 40
    var color: Int = 0xffc766

    override fn update(dt: Float) { this.rotation += dt }
    override fn draw() {
        rect(0, -3, this.length, 6, this.color)
        circle(this.length, 0, 6, this.color)
    }
}

class Robot extends App {
    var root: Node2D = Node2D()

    override fn init() {
        let upper = Arm()
        upper.position = Vec2(160, 90)
        let lower = Arm()
        lower.position = Vec2(40, 0)
        lower.scale = Vec2(0.7, 0.7)
        lower.color = 0x6fe0c0
        upper.addChild(lower)
        this.root.addChild(upper)
    }

    override fn update(dt: Float) { this.root.updateTree(dt) }
    override fn draw() {
        clear(0x171633)
        this.root.drawTree()
    }
}

fn main() { run(Robot(), 320, 180, "Arm", 3) }
```

Inside `draw`, the point (0, 0) is the node's own position. The lower arm sits at (40, 0) in the upper arm, so it stays at the end while both turn.

`updateTree` and `drawTree` start at the root and visit parents before children. Children are drawn on top of their parent, in the order they were added.

## Fields and methods

| Member | Meaning |
| --- | --- |
| `position`, `scale` | A `Vec2` relative to the parent |
| `rotation` | Angle in radians. Positive values turn clockwise on screen |
| `visible` | `false` hides the node and its children |
| `active` | `false` stops updates of the node and its children |
| `addChild(node)` | Attach a node. A node that already has a parent moves |
| `removeChild(node)`, `detach()` | Take a node out of the tree |
| `childCount()`, `childAt(i)`, `parentNode()` | Walk the tree |
| `toWorld(point)`, `toLocal(point)` | Convert from the node's coordinates to the world's, and back |
| `dispose()` | Detach the node and dispose its children |

Nodes may add or remove children during `updateTree`. A child that a node adds to itself in `update` is updated in the same step.

## Find where a part is

Use `toWorld` when something must happen at a child's position, such as a shot leaving a barrel.

```rook
import game

test "the muzzle follows the turret" {
    let tank = Node2D()
    tank.position = Vec2(100, 50)
    let turret = Node2D()
    turret.rotation = 3.141592653589793 / 2
    tank.addChild(turret)
    let muzzle = turret.toWorld(Vec2(20, 0))
    assert(abs(muzzle.x - 100) < 0.001 && abs(muzzle.y - 70) < 0.001, "20 pixels below")
}
```

For images, [`Sprite2D`](/guide/sprites#sprites-in-a-scene-graph) is a ready-made node. The 3D version of this page is [3D nodes](/guide/3d-nodes).
