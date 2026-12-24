# Your first 3D scene

A 3D scene is a `World` with objects, a camera, a sky and lights. This page builds one step by step.

<LiveSample id="cube" />

## A cube

```rook
import game
import three
import three.material as material
import three.mesh as mesh
import three.scene as scene

class First extends App {
    var world: scene.World = scene.World()
    var cube: scene.Node3D = scene.Node3D()

    override fn init() {
        this.cube = this.world.addChild(mesh.cube())
        this.cube.setMaterial(material.pbr(0xff8a5c, 0.5, 0))
        this.world.camera.eye = Vec3(0, 2, -4)
    }

    override fn update(dt: Float) {
        this.cube.rotation.y += dt
        this.world.update(dt)
    }

    override fn draw() {
        clear(0)
        this.world.draw()
        text("HELLO 3D", 12, 12, 0xffffff, 2)
    }
}

fn main() { run(First(), 640, 360, "3D", 2) }
```

What each part does:

1. `mesh.cube()` creates an object with the shape of a cube, one unit wide. Create meshes in `init()`, because they need the window.
2. `addChild` puts it in the world and returns it.
3. `material.pbr(color, roughness, metallic)` sets its surface.
4. The camera stands at `eye` and looks at `target`, which is the origin until you change it.
5. `world.draw()` paints the sky and all objects. Draw 2D text and menus after it.

`import three` provides `Vec3` and the basic types. Each other module is imported with an alias, as in every example on these pages.

## Directions

X points to the right, Y points up and Z points away from the default camera. Angles are in radians. A full turn is 6.28318.

One unit can mean anything, but one meter is a good choice. The default camera sees from 0.05 to 500 units.

## A place to stand

```rook
import game
import three
import three.camera as camera
import three.light as lights
import three.material as material
import three.mesh as mesh
import three.scene as scene

class Garden extends App {
    var world: scene.World = scene.World()
    var view: camera.Orbit = camera.Orbit()

    fn put(node: scene.Node3D, at: Vec3, size: Vec3, color: Int) {
        node.position = at
        node.scale = size
        node.setMaterial(material.pbr(color, 0.8, 0))
        this.world.addChild(node)
    }

    override fn init() {
        this.put(mesh.plane(), Vec3(), Vec3(40, 1, 40), 0x7fa86b)
        this.put(mesh.cylinder(12), Vec3(0, 0.6, 0), Vec3(0.3, 1.2, 0.3), 0x6b4a33)
        this.put(mesh.sphere(16, 10), Vec3(0, 1.8, 0), Vec3(1.8, 1.8, 1.8), 0x4f8f6a)
        this.world.addLight(lights.Point(Vec3(2, 2, -2), 0xffc070, 20, 8))
        this.world.camera = this.view
        this.view.target = Vec3(0, 1, 0)
        this.view.distance = 7
    }

    override fn update(dt: Float) {
        this.view.orbit(dt * 0.3, 0)
        this.world.update(dt)
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Garden(), 640, 360, "Garden", 2) }
```

The camera now circles the tree, a lamp adds warm light, and the sun of the default sky casts shadows where [OpenGL](/guide/performance#renderers) is available.

## Next

- [3D objects](/guide/3d-nodes) moves, groups and hides things.
- [Meshes and models](/guide/models) loads your own files.
- [Materials](/guide/materials), [lights](/guide/lights) and [sky](/guide/sky) shape the look.
- [3D cameras](/guide/3d-cameras) covers orbiting and walking around.
