# Drawing 3D without a scene

`World` suits most games. Two smaller interfaces exist for generated shapes and for full control over each draw.

## Shapes made in code

`Mesh3D` holds corners and colored faces. `OrbitCamera` draws it. This works on both renderers and needs no files, lights or materials.

```rook
import game
import three

class Tower extends App {
    var shape: Mesh3D = Mesh3D()
    var view: OrbitCamera = OrbitCamera()

    override fn init() {
        for i in 0..5 {
            this.shape.block(0, i, 0, 3 - i * 0.5, 0.9, 3 - i * 0.5, 0xff9a6b)
        }
        this.view.target = Vec3(0, 2, 0)
        this.view.distance = 12
    }

    override fn update(dt: Float) { this.view.yaw += dt }

    override fn draw() {
        clear(0x2b2352)
        this.view.draw(this.shape)
    }
}

fn main() { run(Tower(), 320, 180, "Tower", 3) }
```

`quad(a, b, c, d, color)` adds a face from four corners in `vertices`. Every corner is calculated in Rook, so keep these meshes to a few hundred faces. [Citadel](/guide/example-games#citadel) is built this way.

## Each draw by hand

`GpuScene3D` is what `World` uses inside. You tell it what to draw in every frame. `cube.obj` is one of the [example files](/guide/assets#files-for-the-examples).

```rook
import game
import three

class Swarm extends App {
    var pass: GpuScene3D = GpuScene3D()
    var ship: Mesh3DModel = Mesh3DModel()
    var paint: Material3D = Material3D()

    override fn init() {
        this.ship.load("cube.obj")
        this.paint.color = 0x6fe0c0
        this.pass.camera.eye = Vec3(0, 3, -10)
    }

    override fn draw() {
        clear(0)
        this.pass.begin()
        for i in 0..40 {
            let angle = i * 0.157 + frame() * 0.02
            this.pass.draw(this.ship, Vec3(cos(angle) * 5, 0, sin(angle) * 5),
                           Vec3(0, angle, 0), Vec3(0.3, 0.3, 0.3), this.paint)
        }
        this.pass.end()
    }

    override fn shutdown() { this.ship.release() }
}

fn main() { run(Swarm(), 320, 180, "Swarm", 3) }
```

Call `light` and `spotlight` between `begin` and `end` to add lamps. This interface is useful when your game keeps its objects in its own arrays and nodes would only repeat them.

## Thousands of copies

A `MeshBatch3D` keeps the copies of one mesh as plain numbers and draws them with one call. All copies share a material, and `tint` colors each one.

```rook
import game
import three

class Field extends App {
    var pass: GpuScene3D = GpuScene3D()
    var ship: Mesh3DModel = Mesh3DModel()
    var copies: [MeshBatch3D] = []

    override fn init() {
        this.ship.load("cube.obj")
        this.pass.camera.eye = Vec3(0, 12, -30)
        let batch = MeshBatch3D(this.ship)
        for i in 0..900 {
            let copy = batch.add(i % 30 - 15, 0, i / 30 - 15)
            batch.scale(copy, 0.3, 0.3, 0.3)
            batch.tint(copy, paint(i))
        }
        this.copies = [batch]
    }

    override fn draw() {
        clear(0)
        let batch = this.copies[0]
        for i in 0..batch.count() { batch.rotate(i, 0, frame() * 0.02 + i, 0) }
        this.pass.begin()
        batch.draw()
        this.pass.end()
    }

    override fn shutdown() { this.ship.release() }
}

fn paint(i: Int) -> Int {
    if i % 2 == 0 { return 0x6fe0c0 }
    return 0xff9a6b
}

fn main() { run(Field(), 320, 180, "Field", 3) }
```
