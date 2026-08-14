# Large levels

Thousands of objects cost time even when they are small. Join what never moves, load what is near, and leave out what nobody sees.

## Join objects

`level.merge` turns everything below a node into one mesh for each material. A city of a hundred houses with three materials then takes three draw calls.

```rook
import game
import three
import three.level as level
import three.material as material
import three.mesh as mesh
import three.scene as scene

fn main() {
    window(64, 64, "City", 1)
    let world = scene.World()
    let houses = scene.Node3D()
    let brick = material.pbr(0xb0705a, 0.9, 0)
    for i in 0..100 {
        let house = houses.addChild(mesh.cube())
        house.position = Vec3(i % 10 * 3, 0.5, i / 10 * 3)
        house.setMaterial(brick)
    }
    world.addChild(level.merge(houses, 15))
    houses.dispose()
    world.draw()
}
```

- Objects join when they use the same `Material3D` object. Imported models join when their materials are equal.
- The second number is the size of a cell. Objects in different cells stay apart, so the ones outside of the picture still cost nothing. Leave it out for a small level.
- Nothing inside can move or change afterwards. Keep doors and other moving things out of it.

## Load in pieces

`Chunks` makes the squares around the camera and disposes of those far away. Your function gets the numbers of a square and returns its objects, placed from the corner of that square.

```rook
import game
import three
import three.level as level
import three.mesh as mesh
import three.scene as scene

class Land extends App {
    var world: scene.World = scene.World()
    var land: [level.Chunks] = []

    override fn init() {
        let chunks = level.Chunks(20, 2, fn(x: Int, z: Int) -> scene.Node3D {
            let square = scene.Node3D()
            let floor = square.addChild(mesh.plane())
            floor.position = Vec3(10, 0, 10)
            floor.scale = Vec3(19, 1, 19)
            return square
        })
        this.world.addChild(chunks)
        this.land = [chunks]
    }

    override fn update(dt: Float) {
        this.world.camera.eye.z += dt * 10
        this.world.camera.target.z += dt * 10
        this.land[0].follow(this.world.camera.eye)
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Land(), 640, 360, "Land", 2) }
```

One call of `follow` makes one square, the nearest first, so a frame never waits for all of them. Raise `budget` for more. `follow` returns true once everything is there, which is useful for a loading screen.

## Leave out what is hidden

A `Hideable` holds objects inside of a box. The graphics card checks whether anything in front hides the box, and then its objects are left out. Rooms behind walls and houses behind houses cost almost nothing.

```rook
import game
import three
import three.level as level
import three.mesh as mesh
import three.scene as scene

fn main() {
    window(64, 64, "Room", 1)
    let world = scene.World()
    let room = level.Hideable(Vec3(-4, 0, 6), Vec3(4, 3, 14))
    room.addChild(mesh.sphere(32, 20)).position = Vec3(0, 1, 10)
    world.addChild(room)
    world.draw()
    print(room.hidden)
}
```

The answer comes a few frames later. Make the box a little larger than its objects, so that they appear in time. It helps with groups that are expensive to draw, and not with single small objects. Shadows of hidden objects stay. The software renderer always draws them.

## Marks on surfaces

<LiveSample id="decals" />

`Decals` puts images on the surfaces of other objects, such as bullet holes, footprints or signs. They bend around corners and edges.

```rook
import game
import three.camera as camera
import three.decals as decals
import three.mesh as mesh
import three.ray as ray
import three.scene as scene

class Range extends App {
    var world: scene.World = scene.World()
    var holes: [decals.Decals] = []

    override fn init() {
        this.world.addChild(mesh.cube())
        this.holes = [decals.Decals(texture("sprites.png"), 100)]
    }

    override fn update(dt: Float) {
        if !pressed("pointer") { return }
        let hit = ray.pointer(this.world.camera).cast(this.world.root)
        if hit.found { this.holes[0].add(hit.node, hit.point, hit.normal, 0.2, 0.2) }
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Range(), 640, 360, "Range", 2) }
```

- The first value is the object that carries the mark. The mark covers it and everything below it, and moves along. Use `world.root` for a mark across several objects that stay in place.
- The last two numbers can be followed by a turn in radians and a depth. A small depth keeps a mark off the wall behind a thin object.
- The oldest marks go once there are more than the limit.
- `material` sets the color, roughness and other maps for all marks of one `Decals`.
- Marks do not follow the bones of an animated model.
