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

Put a `.glb`, `.gltf` or `.obj` file in `assets`. The example uses `hamlet.glb` from the [example files](/guide/assets#files-for-the-examples).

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
        let model = this.world.addChild(mesh.load("hamlet.glb"))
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
| Node hierarchy, any number of meshes | Draco and other mesh compression |
| Skins with four bones for each vertex, animations of nodes, and up to 256 shape keys for each mesh | |
| Base color, surface, normal, emissive and occlusion maps | GPU instancing in the file |
| Opaque, masked and transparent materials | Cameras and lights in the file |
| Unlit and emissive strength extensions | |

In Blender, export as **glTF Binary (.glb)** and leave compression off. Castrel shows Blender's up direction correctly with the default export settings.

glTF counts x from right to left when you look along z, and Castrel from left to right. A model therefore appears as in a mirror. Set `node.scale.x = -1` if it has text on it, or if it matters which hand holds the sword.

## Animated models

An `animation.Rig` is a copy of a model with a pose of its own. An `animation.Player` plays the clips of the file on it.

<LiveSample id="animated-model" />

```rook
import game
import three
import three.animation as animation
import three.mesh as mesh
import three.scene as scene

class Walk extends App {
    var world: scene.World = scene.World()
    var hero: [animation.Player] = []

    override fn init() {
        let rig = animation.Rig(mesh.load("hero.glb").mesh)
        let node = this.world.addChild(rig.node())
        node.rotation.y = 0.5
        this.hero = [animation.Player(rig)]
        this.world.camera.eye = Vec3(0, 1.2, 3)
        this.world.camera.target = Vec3(0, 0.75, 0)
    }

    override fn update(dt: Float) {
        // Goes on if this clip already plays, and fades over 0.2 seconds if it does not.
        this.hero[0].play(match down("space") { true => "run", false => "idle" })
        this.hero[0].update(dt)
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Walk(), 640, 360, "Walk", 2) }
```

| `Player` | Effect |
| --- | --- |
| `play(clip, loop, fade)` | Start a clip, or go on with it. It repeats and fades for 0.2 seconds unless you say otherwise |
| `restart(clip, loop, fade)` | Start it again, even if it plays |
| `update(dt)` | Move on in time |
| `speed`, `time`, `stop()` | Change the pace, jump, or hold the pose |
| `finished()` | A clip that does not repeat has reached its end |

| `Rig` | Effect |
| --- | --- |
| `clips()`, `hasClip(clip)`, `duration(clip)` | The clips of the file and their length in seconds |
| `setPose(clip, time)` | Show one moment. The same call always gives the same pose |
| `blendPose(clip, time, other, otherTime, amount)` | Mix two poses |
| `rest()` | Go back to the pose of the file |
| `find(name)`, `nodePosition(index)`, `nodeTransform(index)` | Where a bone is inside the model, for example to put a hat on a head |

A rig needs no skin. Doors, wheels and other nodes with animations work the same way. Animated models cast shadows, take [materials](/guide/materials) and [shaders](/guide/shaders), and work with both renderers.

The graphics card moves the vertices, so a crowd costs the processor [very little](/guide/performance#animated-models). [Moving characters](/guide/3d-animation) shows how to mix clips, react to steps, and move faces and hair.

## Parts of a model

A part is a mesh with one material. Hide parts to change the clothes of a character, or find the part that you need by its name.

```rook
import game
import three
import three.mesh as mesh

fn main() {
    window(64, 64, "Parts", 1)
    let hero = mesh.load("hero.glb").mesh
    for part in 0..hero.partCount() {
        let material = hero.materialName(hero.partMaterial(part))
        print("${hero.partName(part)} of ${material}, radius ${hero.partBounds(part)[3]}")
        if material == "steel" { hero.showPart(part, false) }
    }
}
```

`mesh.nearest()` shows the pixels of the textures without smoothing, for models with pixel art. For materials that you create yourself, set `material.nearest`.

## Models from elsewhere

`loadBytes` reads a `.glb` file that is not in `assets`, such as one that the player chose or a server sent. All of its data must be in the file.

```rook ignore
let model = Mesh3DModel()
model.loadBytes(core.expect(fs.readBytes(path)))
```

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

## Meshes made by the game

A `Builder` collects vertices and triangles. `build()` returns an object like any other mesh.

```rook
import game
import three
import three.material as material
import three.mesh as mesh
import three.scene as scene

class Waves extends App {
    var world: scene.World = scene.World()
    var water: scene.Node3D = scene.Node3D()
    var shape: mesh.Builder = mesh.Builder()

    override fn init() {
        for z in 0..30 {
            for x in 0..30 { this.shape.vertex(x - 15, 0, z, x / 30.0, z / 30.0) }
        }
        for z in 0..29 {
            for x in 0..29 {
                let a = z * 30 + x
                this.shape.quad(a, a + 30, a + 31, a + 1)
            }
        }
        this.water = this.world.addChild(this.shape.build())
        this.water.setMaterial(material.pbr(0x3f9fd8, 0.2, 0))
        this.world.camera.eye = Vec3(0, 7, -8)
        this.world.camera.target = Vec3(0, 0, 8)
    }

    override fn update(dt: Float) {
        for i in 0..this.shape.count() {
            let x = i % 30 - 15
            let z = i / 30
            this.shape.move(i, x, sin(x * 0.6 + frame() * 0.05) * 0.4 + sin(z * 0.5) * 0.3, z)
        }
        this.shape.apply(this.water.mesh)
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Waves(), 640, 360, "Waves", 2) }
```

- The corners of a triangle go clockwise when you look at its front. `quad` takes the four corners in the same way.
- Normals come from the faces around each vertex, so shared vertices look smooth. For a hard edge, add the vertices of each face separately, or set a direction with `normal`.
- `apply(mesh)` shows changes. It is fast enough for every frame while the triangles stay the same. All copies of the mesh change with it.

## Lines in a scene

`Lines` is an object made of lines. Things in front hide them, and their thickness is in units of the canvas at every distance.

```rook
import game
import three
import three.lines as lines
import three.mesh as mesh
import three.scene as scene

class Plan extends App {
    var world: scene.World = scene.World()

    override fn init() {
        this.world.addChild(mesh.sphere(32, 20))
        let marks = lines.Lines()
        marks.width = 2
        marks.grid(5, 1, 0x3b4668)
        marks.circle(Vec3(), Vec3(0, 1, 0), 1.5, 0xffd27a)
        marks.arrow(Vec3(0, 2, 0), Vec3(0, 0.8, 0), 0xffffff)
        marks.box(Vec3(), Vec3(3, 3, 3), 0x6fe0c0)
        this.world.addChild(marks)
        this.world.camera.eye = Vec3(3, 4, -7)
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Plan(), 640, 360, "Plan", 2) }
```

There are also `line`, `path`, `sphere` and `axes`. `onTop` shows the lines through everything, and `opacity` makes them see-through. For lines that change in every frame, call `clear()` and add them again.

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
