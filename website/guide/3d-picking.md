# Rays and picking

Find out which 3D object the pointer is over, what a shot hits, and where a player may walk.

<LiveSample id="picking" />

## React to the pointer

A `Picker` watches a world. Call `update()` once in each step.

```rook
import game
import three
import three.material as material
import three.mesh as mesh
import three.ray as ray
import three.scene as scene

class Doors extends App {
    var world: scene.World = scene.World()
    var picker: ray.Picker = ray.Picker(scene.World())

    override fn init() {
        for i in 0..3 {
            let door = this.world.addChild(mesh.cube())
            door.position.x = (i - 1) * 1.5
            door.setMaterial(material.pbr(0x5a78c8, 0.6, 0))
        }
        this.picker = ray.Picker(this.world)
    }

    override fn update(dt: Float) {
        this.picker.update()
        if this.picker.clicked { this.picker.hover.node.position.y += 0.5 }
    }

    override fn draw() {
        clear(0)
        this.world.draw()
        if this.picker.hover.found { text("Open", mouseX(), mouseY() - 12, 0xffffff, 1) }
    }
}

fn main() { run(Doors(), 640, 360, "Doors", 2) }
```

| Field or method | Meaning |
| --- | --- |
| `hover` | The object under the pointer as a `Hit`. Check `hover.found` first |
| `clicked` | The object was pressed and released in this step |
| `held` | The object that was pressed, until the button or finger is up |
| `changed` | The pointer reached or left an object in this step |
| `ignore(node)` | Leave out an object, such as the floor |

`update(true)` pauses the picker, for example while the pointer is over a button of the interface.

## What a hit tells you

| Field | Meaning |
| --- | --- |
| `found` | Whether there was anything. The other fields only count then |
| `node` | The object |
| `point`, `distance` | Where, and how far from the start |
| `normal` | The direction that the surface faces there |
| `u`, `v`, `part` | The place in the texture, and the [part of the model](/guide/models) |

## Cast your own rays

A `Ray` starts at a place and has a direction of any length. `cast` returns the nearest visible object of a node and everything below it.

```rook
import game
import three
import three.mesh as mesh
import three.ray as ray

fn main() {
    window(64, 64, "Shot", 1)
    let wall = mesh.cube()
    wall.position.z = 4
    let shot = ray.Ray(Vec3(0, 0, 0), Vec3(0, 0, 1))
    let hit = shot.cast(wall, 50)
    assert(hit.found && hit.distance == 3.5, "the wall is 3.5 units away")
}
```

- `ray.pointer(camera)` is the ray under the pointer, and `ray.through(camera, x, y)` the one through any place on the canvas.
- `ray.onCanvas(camera, place)` goes the other way, for names above characters. Its `z` is negative behind the camera.
- `node(object)` tests a single object.
- `sphere`, `box`, `capsule` and `plane` test simple shapes that are not part of a scene. From inside a sphere or capsule, the ray hits the surface on the way out. From inside a box, it hits at distance zero.

Rays follow the exact triangles. A mesh prepares for that with its first ray and answers quickly from then on. Models with bones are tested in their current pose, which takes longer.

## Walk along walls and floors

`ray.pushOut(object, center, radius)` moves a ball out of a mesh and returns where it belongs. Treat the player as a ball: move it, then push it out of everything solid.

```rook
import game
import three
import three.mesh as mesh
import three.ray as ray
import three.scene as scene

class Roll extends App {
    var world: scene.World = scene.World()
    var ball: scene.Node3D = scene.Node3D()
    var solid: [scene.Node3D] = []
    var fall: Float = 0

    override fn init() {
        let ground = mesh.plane()
        ground.scale = Vec3(20, 1, 20)
        let ramp = mesh.cube()
        ramp.scale = Vec3(3, 0.4, 5)
        ramp.rotation.x = -0.3
        this.solid = [ground, ramp]
        for item in this.solid { this.world.addChild(item) }
        this.ball = this.world.addChild(mesh.sphere(24, 16))
        this.ball.position = Vec3(0, 3, -3)
        this.world.camera.eye = Vec3(0, 5, -9)
    }

    override fn update(dt: Float) {
        this.fall -= 9 * dt
        var place = this.ball.position + Vec3(0, this.fall * dt, 0)
        if down("left") { place.x -= 3 * dt }
        if down("right") { place.x += 3 * dt }
        if down("up") { place.z += 3 * dt }
        if down("down") { place.z -= 3 * dt }
        for item in this.solid {
            let free = ray.pushOut(item, place, 0.5)
            if free.y > place.y { this.fall = 0 }
            place = free
        }
        this.ball.position = place
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Roll(), 640, 360, "Roll", 2) }
```

`ray.nearest(object, center, radius)` only looks: it returns the nearest place on the mesh. `spheresTouch`, `boxesTouch` and `sphereBoxTouch` answer yes or no for simple shapes.
