# 3D objects

Everything in a `World` is a `Node3D`. A node has a position, a rotation and a scale, and it can have children that move with it.

## Position, rotation, scale

| Field | Meaning |
| --- | --- |
| `position` | Place relative to the parent |
| `rotation` | Angles around X, Y and Z in radians, applied in this order |
| `scale` | Size along each axis. `Vec3(1, 1, 1)` is normal, and 0 shows nothing |
| `visible` | `false` hides the node and its children |
| `active` | `false` stops `update` for the node and its children |
| `wireframe` | Draw edges only |
| `maxDistance` | Hide beyond this distance from the camera. 0 means never |

## Parents and children

Build an object from parts, then move the whole thing through its parent.

```rook
import game
import three
import three.material as material
import three.mesh as mesh
import three.scene as scene

class Robot extends scene.Node3D {
    var arm: scene.Node3D = scene.Node3D()
    var time: Float = 0

    constructor() {
        super()
        let body = this.addChild(mesh.cube())
        body.position = Vec3(0, 1, 0)
        body.scale = Vec3(0.8, 1.2, 0.5)
        body.setMaterial(material.pbr(0x5f8bff, 0.5, 0.2))

        this.arm = this.addChild(scene.Node3D())
        this.arm.position = Vec3(0.5, 1.5, 0)
        let hand = this.arm.addChild(mesh.cube())
        hand.position = Vec3(0.4, 0, 0)
        hand.scale = Vec3(0.8, 0.2, 0.2)
        hand.setMaterial(material.pbr(0xffd27a, 0.5, 0))
    }

    override fn update(dt: Float) {
        this.time += dt
        this.arm.rotation.z = sin(this.time * 4) * 0.6
    }
}

class Yard extends App {
    var world: scene.World = scene.World()

    override fn init() {
        for i in 0..3 {
            let robot = Robot()
            robot.position = Vec3((i - 1) * 2.4, 0, 0)
            this.world.addChild(robot)
        }
    }

    override fn update(dt: Float) { this.world.update(dt) }
    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Yard(), 640, 360, "Robots", 2) }
```

The empty node `arm` is the shoulder. The hand hangs off it, so turning the shoulder swings the hand.

A class that extends `Node3D` can override `update(dt)` with its own behavior. `world.update(dt)` calls it for every active node. If a node changes parents during the update, it still runs only once.

## Add and remove

| Method | Effect |
| --- | --- |
| `world.addChild(node)`, `node.addChild(child)` | Attach and return the child |
| `removeChild(child)`, `child.detach()` | Take it out. It can be added again |
| `childCount()`, `childAt(i)` | Go through the children |
| `dispose()` | Remove the node with its children and free their meshes |

Hiding a node with `visible = false` is cheaper than removing and creating it.

## Convert positions

`toWorld(point)` turns a point relative to the node into world coordinates, and `toLocal(point)` does the reverse. This finds the tip of a sword or the end of a barrel.

```rook
import three
import three.scene as scene

test "the muzzle follows the turret" {
    let turret = scene.Node3D()
    turret.position = Vec3(10, 2, 0)
    turret.rotation.y = 1.570796
    let muzzle = turret.toWorld(Vec3(0, 0, 3))
    assert(abs(muzzle.x - 13) < 0.001 && abs(muzzle.z) < 0.001, "turned to the right")
}
```

## Distance checks

There are no built-in 3D collisions. For pickups and simple enemies, compare distances.

```rook
import three

fn near(a: Vec3, b: Vec3, range: Float) -> Bool { return (a - b).length() < range }

fn main() {
    assert(near(Vec3(0, 0, 0), Vec3(1, 1, 0), 1.5), "close enough")
}
```

For levels on a flat floor, treat X and Z as a 2D plane and use [boxes](/guide/collisions).
