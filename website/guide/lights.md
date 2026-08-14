# Lights

A new world already has a sun. Add lamps and spotlights for mood and for scenes indoors.

<LiveSample id="lights-3d" />

## The sun

The sun belongs to the sky and lights everything from one direction.

```rook
import game
import three
import three.light as lights
import three.mesh as mesh
import three.scene as scene

class Evening extends App {
    var world: scene.World = scene.World()

    override fn init() {
        lights.Sun(Vec3(-0.8, 0.3, -0.4), 0xffb070, 2.5).apply(this.world.sky)
        this.world.sky.ambient = 0.2
        this.world.addChild(mesh.sphere(32, 20))
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Evening(), 640, 360, "Evening", 2) }
```

The direction points from the ground towards the sun. A small Y value puts it low in the sky. `ambient` is the light that reaches every side, including shaded ones.

For a night scene, set `sky.intensity = 0` and use a low `ambient`.

## Lamps

`Point(position, color, power, radius)` shines in all directions. Its light gets weaker with distance and ends at the radius.

```rook
import game
import three
import three.light as lights
import three.material as material
import three.mesh as mesh
import three.scene as scene

class Hall extends App {
    var world: scene.World = scene.World()
    var lamp: lights.Point = lights.Point(Vec3(0, 1.5, 0), 0xffa050, 25, 10)
    var time: Float = 0

    override fn init() {
        let floor = this.world.addChild(mesh.plane())
        floor.scale = Vec3(30, 1, 30)
        floor.setMaterial(material.pbr(0x6b6a80, 0.8, 0))
        this.world.sky.intensity = 0
        this.world.sky.ambient = 0.08
        this.world.sky.background = false
        this.world.addLight(this.lamp)
    }

    override fn update(dt: Float) {
        this.time += dt
        this.lamp.power = 25 + sin(this.time * 13) * 3 + sin(this.time * 31) * 2
        this.lamp.position.x = sin(this.time) * 2
    }

    override fn draw() {
        clear(0x0b0c14)
        this.world.draw()
    }
}

fn main() { run(Hall(), 640, 360, "Torch", 2) }
```

Change the fields of a light at any time to make it move or flicker.

## Spotlights

<LiveSample id="spotlights" />

`Spot(position, direction, color, power, radius)` shines in a cone. `cone(inner, outer)` sets two angles in radians, measured from the middle of the beam. The light is full inside the first and fades out until the second, which can be at most a quarter turn.

```rook
import three
import three.light as lights
import three.scene as scene

fn main() {
    let world = scene.World()
    let beam = lights.Spot(Vec3(0, 5, 0), Vec3(0, -1, 0), 0xffffff, 150, 12)
    beam.cone(0.2, 0.4)
    world.addSpotLight(beam)
}
```

## Light with an area

An `AreaLight3D` is a panel, such as a window, a screen or a neon sign. It lights softly to one side, and smooth surfaces show its shape.

```rook
import game
import three
import three.mesh as mesh
import three.scene as scene

fn main() {
    window(64, 64, "Window", 1)
    let world = scene.World()
    world.addChild(mesh.plane()).scale = Vec3(10, 1, 10)
    let panel = AreaLight3D()
    panel.position = Vec3(0, 2, 3)
    panel.direction = Vec3(0, -0.3, -1)
    panel.width = 3
    panel.height = 1.5
    panel.color = 0xbfd8ff
    panel.power = 40
    panel.radius = 12
    world.addAreaLight(panel)
    world.draw()
}
```

The panel itself is invisible. Put an unlit object at its place. From far away it is as bright as a lamp with the same `power`. Area lights cast no shadows.

## Shadows of lamps

<LiveSample id="lamp-shadows" />

Set `castsShadow` on a lamp or a spotlight, and objects block its light. This needs [OpenGL](/guide/performance#renderers).

```rook
import game
import three
import three.light as lights
import three.mesh as mesh
import three.scene as scene

class Room extends App {
    var world: scene.World = scene.World()

    override fn init() {
        let floor = this.world.addChild(mesh.plane())
        floor.scale = Vec3(12, 1, 12)
        let wall = this.world.addChild(mesh.cube())
        wall.scale = Vec3(0.2, 3, 4)
        wall.position.y = 1.5
        let lamp = lights.Point(Vec3(-2, 2, 0), 0xffb060, 30, 12)
        lamp.castsShadow = true
        this.world.addLight(lamp)
        this.world.sky.intensity = 0.1
        this.world.camera.eye = Vec3(0, 7, -7)
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Room(), 640, 360, "Room", 2) }
```

- A lamp draws the objects around it six times, once for each side. A spotlight draws them once and is much cheaper.
- `world.sky.lampShadowSize` is the detail of each shadow, a power of two from 64 to 1024. It starts at 512.
- An object with `castsShadow = false` in its material lets the light through. The bulb itself needs that.

## Limits

- Up to 256 lights can be active in one frame, and up to 128 of them can be area lights. Each pixel only calculates the lights that reach it, so many small lights are cheap and many large ones are not.
- The first 16 lamps and spotlights are the exception: every pixel looks at them. More than that, and every area light, needs a larger shader, which old phones notice.
- A scene can hold 24 lamp shadows. A lamp needs 6 of them, a spotlight 1, and one with a cone wider than 1.2 also 6.
- Lamps shine through walls until you set `castsShadow`.
- `power` goes from 0 to 1,000,000. Double the distance needs about four times the power.
- The software renderer lights each face as a whole. A lamp hardly shows on one large floor there, so test lamps with [OpenGL](/guide/performance#renderers).
