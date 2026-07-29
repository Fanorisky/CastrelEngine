# 3D cameras

A camera has a place, a point to look at and a field of view. Castrel has ready-made cameras for circling an object and for walking around.

## The basic camera

| Field | Meaning | Start value |
| --- | --- | --- |
| `eye` | Where the camera stands | `Vec3(0, 2, -6)` |
| `target` | The point in the middle of the picture | The origin |
| `fov` | Vertical angle of view in degrees, 1 to 175 | 60 |
| `nearPlane`, `farPlane` | The visible range | 0.05 and 500 |

A small `fov` flattens the picture like a telephoto lens. A large one feels fast and wide.

## Follow a target

Move the eye behind the player and smooth it a little.

```rook
import game
import three
import three.material as material
import three.mesh as mesh
import three.scene as scene

class Chase extends App {
    var world: scene.World = scene.World()
    var car: scene.Node3D = scene.Node3D()

    override fn init() {
        let ground = this.world.addChild(mesh.plane())
        ground.scale = Vec3(200, 1, 200)
        ground.setMaterial(material.pbr(0x7fa86b, 0.9, 0))
        this.car = this.world.addChild(mesh.cube())
        this.car.position.y = 0.5
    }

    override fn update(dt: Float) {
        let car = this.car
        if down("left") { car.rotation.y -= 2 * dt }
        if down("right") { car.rotation.y += 2 * dt }
        let ahead = Vec3(sin(car.rotation.y), 0, cos(car.rotation.y))
        car.position = car.position + ahead * (6 * dt)

        let camera = this.world.camera
        let wanted = car.position - ahead * 6 + Vec3(0, 3, 0)
        camera.eye = camera.eye + (wanted - camera.eye) * min(1, 4 * dt)
        camera.target = car.position + ahead * 2
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Chase(), 640, 360, "Chase", 2) }
```

## Orbit

`Orbit` circles its `target` at a `distance`. `orbit(horizontal, vertical)` turns it, for example with the mouse.

```rook
import game
import game.input as input
import three
import three.camera as camera
import three.mesh as mesh
import three.scene as scene

class Inspect extends App {
    var world: scene.World = scene.World()
    var view: camera.Orbit = camera.Orbit()

    override fn init() {
        this.world.addChild(mesh.torus(48, 20, 0.15))
        this.world.camera = this.view
        this.view.distance = 3
        this.view.apply()
    }

    override fn update(dt: Float) {
        if down("pointer") {
            this.view.orbit(input.mouseDeltaX() * 0.008, input.mouseDeltaY() * 0.008)
        }
        if mouseWheelY() != 0 {
            this.view.distance = clamp(this.view.distance - mouseWheelY() * 0.3, 1.5, 8)
            this.view.apply()
        }
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Inspect(), 640, 360, "Inspect", 2) }
```

After changing `target`, `distance`, `yaw` or `pitch` yourself, call `apply()` to update the camera's place.

## A camera for players

`Viewer` is an `Orbit` that reads the pointer itself and moves smoothly. Dragging turns, dragging with the right button moves, and the wheel zooms. On a touch screen, one finger turns and two fingers move and zoom.

```rook
import game
import three
import three.camera as camera
import three.mesh as mesh
import three.scene as scene

class Museum extends App {
    var world: scene.World = scene.World()
    var view: camera.Viewer = camera.Viewer()

    override fn init() {
        this.world.addChild(mesh.torus(48, 20, 0.15))
        this.world.camera = this.view
        this.view.distance = 4
        this.view.minDistance = 2
        this.view.maxDistance = 12
        this.view.panLimit = 1.5
    }

    override fn update(dt: Float) { this.view.update(dt) }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Museum(), 640, 360, "Museum", 2) }
```

| Field or method | Effect |
| --- | --- |
| `minDistance`, `maxDistance`, `minPitch`, `maxPitch` | How far the player can go |
| `panLimit`, `home` | How far the target can move from its home. 0 is no limit |
| `smoothness` | How fast the camera follows. 0 moves it at once |
| `turnSpeed`, `zoomSpeed` | How strongly it reacts |
| `turn`, `zoom`, `pan`, `focus` | Move it from your code, just as smoothly |

`update(dt, false)` ignores the pointer, for example while the player drags something else.

## Walk and look around

`Free` is a first-person camera. `look` turns it and `move(right, up, forward)` moves it in the direction it faces.

```rook
import game
import game.input as input
import three
import three.camera as camera
import three.mesh as mesh
import three.scene as scene

class Walk extends App {
    var world: scene.World = scene.World()
    var head: camera.Free = camera.Free()

    override fn init() {
        input.cursor(false, true)
        let ground = this.world.addChild(mesh.plane())
        ground.scale = Vec3(60, 1, 60)
        this.world.camera = this.head
        this.head.eye = Vec3(0, 1.7, -5)
        this.head.look(0, 0)
    }

    override fn update(dt: Float) {
        this.head.look(input.mouseDeltaX() * 0.003, -input.mouseDeltaY() * 0.003)
        var side: Float = 0
        var ahead: Float = 0
        if down("key.a") { side -= 1 }
        if down("key.d") { side += 1 }
        if down("key.w") { ahead += 1 }
        if down("key.s") { ahead -= 1 }
        this.head.move(side * 4 * dt, 0, ahead * 4 * dt)
        this.head.eye.y = 1.7
        this.head.look(0, 0)
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Walk(), 640, 360, "Walk", 2) }
```

Fixing `eye.y` keeps the player on the ground. The call to `look(0, 0)` updates the target after that change.

## Without perspective

`camera.Orthographic(height)` shows objects at the same size at any distance. `height` is the visible height in units. Use it for isometric games, minimaps and side views.

```rook
import game
import three
import three.camera as camera
import three.mesh as mesh
import three.scene as scene

class Isometric extends App {
    var world: scene.World = scene.World()

    override fn init() {
        let view = camera.Orthographic(8)
        view.eye = Vec3(-10, 10, -10)
        this.world.camera = view
        for i in 0..5 {
            let block = this.world.addChild(mesh.cube())
            block.position = Vec3(i - 2, i * 0.5, 0)
        }
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Isometric(), 640, 360, "Isometric", 2) }
```

To show two views at once, draw one of them into a [render target](/guide/effects#render-to-a-texture).
