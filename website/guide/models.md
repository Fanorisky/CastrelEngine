# Meshes and models

A mesh is the shape of a 3D object. Castrel creates simple shapes itself and loads the rest from files.

<LiveSample id="model" />

## Built-in shapes

| Function | Shape |
| --- | --- |
| `mesh.cube()` | Cube |
| `mesh.plane()` | Flat square, facing up |
| `mesh.sphere(segments, rings)` | Sphere |
| `mesh.cylinder(segments)` | Cylinder |
| `mesh.cone(segments)` | Cone |
| `mesh.torus(segments, sides, tube)` | Ring. `tube` is its thickness, more than 0 and less than 0.25 |

All of them are one unit in size and centered on their node. Segments go from 3 to 512. A sphere of 24 by 16 looks round from most distances, and fewer segments give a faceted look and draw faster.

## Load a model

Put a `.glb`, `.gltf` or `.obj` file in `assets`. The example uses `cloudstep.glb` from the [example files](/guide/assets#files-for-the-examples).

```rook
import game
import three
import three.camera as camera
import three.mesh as mesh
import three.scene as scene

class Viewer extends App {
    var world: scene.World = scene.World()
    var view: camera.Orbit = camera.Orbit()

    override fn init() {
        let model = this.world.addChild(mesh.load("cloudstep.glb"))
        let bounds = model.mesh.bounds()
        this.world.camera = this.view
        this.view.target = Vec3(bounds[0], bounds[1], bounds[2])
        this.view.distance = bounds[3] * 2.2
    }

    override fn update(dt: Float) { this.view.orbit(dt * 0.4, 0) }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Viewer(), 640, 360, "Viewer", 2) }
```

`bounds()` returns the center and radius of a sphere around the model. The example uses it to fit a model on screen when you do not know its size. For very small or very large models, also set the camera's `nearPlane` and `farPlane`.

A glTF model brings its own materials and textures. `setMaterial` replaces them all with one material.

## What glTF files may contain

| Supported | Not supported |
| --- | --- |
| Node hierarchy, any number of meshes | Skeletal and node animation |
| Base color, surface, normal, emissive and occlusion maps | Morph targets |
| Opaque, masked and transparent materials | Draco and other mesh compression |
| Unlit and emissive strength extensions | Cameras and lights in the file |

A file with a skin (armature) or GPU instancing is refused with an error, so apply the armature modifier and export a plain mesh. Animations are ignored. In Blender, export as **glTF Binary (.glb)**, apply modifiers and leave compression off. Castrel shows Blender's up direction correctly with the default export settings.

## Many copies

`mesh.instance` creates another object that shares the mesh. The renderer draws copies that share a mesh and image maps together, so hundreds of them are cheap.

<LiveSample id="instances" />

```rook
import game
import game.math as math
import three
import three.material as material
import three.mesh as mesh
import three.scene as scene

class Field extends App {
    var world: scene.World = scene.World()

    override fn init() {
        let rock = mesh.sphere(8, 6)
        let stone = material.pbr(0x9a94a8, 0.9, 0)
        let random = math.RandomStream(4)
        for i in 0..200 {
            let copy = mesh.instance(rock.mesh)
            copy.position = Vec3(random.nextFloat() * 20 - 10, 0, random.nextFloat() * 20)
            copy.setMaterial(stone)
            this.world.addChild(copy)
        }
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Field(), 640, 360, "Rocks", 2) }
```

Copies may differ in color, roughness and similar values. A different image map, transparency mode or wireframe setting starts a new group.

## Less detail far away

`addLOD(distance, mesh)` switches to a simpler mesh from that distance on. `maxDistance` hides the object completely.

```rook
import game
import three
import three.mesh as mesh

fn main() {
    window(64, 64, "Detail", 1)
    let ball = mesh.sphere(48, 32)
    ball.addLOD(15, mesh.sphere(16, 10).mesh)
    ball.addLOD(40, mesh.sphere(8, 6).mesh)
    ball.maxDistance = 120
}
```

Distances must increase from one level to the next.

## Free memory

`node.dispose()` releases the meshes of a node and its children. Copies keep the shared data alive until the last one is gone. A game that loads everything once at the start does not need this.
