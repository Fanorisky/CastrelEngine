# 3D particles

An `Emitter3D` is a scene object that throws out small squares which always face the camera. Use it for fire, smoke, magic and dust.

<LiveSample id="particles-3d" />

```rook
import game
import game.graphics as gfx
import three
import three.particles as particles
import three.scene as scene

class Fountain extends App {
    var world: scene.World = scene.World()

    override fn init() {
        let water = particles.Emitter3D(5)
        water.rate = 120
        water.capacity = 300
        water.lifetime = 1.6
        water.speed = 0.8
        water.velocity = Vec3(0, 5, 0)
        water.gravity = -7
        water.size = 0.15
        water.color = gfx.Color(0xbfe8ff, 0.8)
        water.endColor = gfx.Color(0x3f7fd0, 0)
        this.world.addChild(water)
    }

    override fn update(dt: Float) { this.world.update(dt) }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Fountain(), 640, 360, "Fountain", 2) }
```

`world.update(dt)` advances the emitter together with the other objects. The number passed to `Emitter3D` is a random seed.

| Field | Meaning |
| --- | --- |
| `rate` | New particles per second. 0 for bursts only |
| `capacity` | Most particles alive at once |
| `lifetime` | Seconds until a particle disappears |
| `speed` | Speed in a random direction |
| `velocity` | Extra speed in one direction |
| `gravity` | Vertical acceleration. Negative values fall |
| `size`, `endSize` | Size at the start and end |
| `color`, `endColor` | Color and transparency at the start and end |
| `texture` | An image instead of plain squares |
| `emitting` | `false` stops the stream |

`emit(count)` makes a burst, `count()` returns how many are alive and `clear()` removes them.

::: tip
In 2D, Y grows downwards and positive gravity falls. In 3D, Y grows upwards and falling needs a negative number.
:::

Particles belong to the emitter, so they move along with it. For a trail behind a moving object, leave the emitter in place and move it only for each burst after the old one has ended, or use several emitters.

A round, soft image makes smoke and glows look better than squares. Keep the number of large, transparent particles low, because each one is painted over the others.

## Thousands of particles

The graphics card moves the particles of a `Particles3D`. A frame only sends the new ones, so tens of thousands cost the processor almost nothing.

<LiveSample id="portal" />

```rook
import game
import game.particles as motion
import three
import three.particles as particles
import three.scene as scene

class Snowfall extends App {
    var world: scene.World = scene.World()

    override fn init() {
        let snow = particles.Particles3D(7)
        snow.recipe.image = motion.SOFT
        snow.recipe.shape = particles.BOX
        snow.recipe.width = 24
        snow.recipe.depth = 24
        snow.recipe.directionY = -1
        snow.recipe.spread = 0.3
        snow.recipe.rate = 1500
        snow.recipe.lifetime = 6
        snow.recipe.capacity = 9000
        snow.recipe.speed = 1.6
        snow.recipe.speedVariation = 0.4
        snow.recipe.size = 0.07
        snow.recipe.colors = [motion.ColorAt(0, "#ffffff")]
        snow.position.y = 8
        this.world.addChild(snow)
        snow.warm(6)
    }

    override fn update(dt: Float) { this.world.update(dt) }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Snowfall(), 640, 360, "Snowfall", 2) }
```

The recipe has the same fields as [the one in 2D](/guide/particles#effects-with-images-and-gradients), with these differences:

| Field | Meaning |
| --- | --- |
| `shape`, `width`, `height`, `depth` | `POINT`, `SPHERE`, `SHELL`, `BOX`, `DISK` or `RING` |
| `directionX`, `directionY`, `directionZ`, `spread` | A cone around this way. It turns with the node |
| `gravityX`, `gravityY`, `gravityZ` | Acceleration. A negative Y falls |
| `brightness` | Above 1 it shines, together with a [glow](/guide/sky) |
| `stretch` | Particles lie along their way and get longer with their speed, for rain and sparks |
| `attached` | Particles move with the node. Otherwise they stay behind it |

- `sizes` and `colors` take up to eight steps.
- When the capacity is reached, new particles replace the oldest.
- Gravity, drag and gradients apply to all particles at once, also those already in the air.
- Particles in one cloud are not sorted by distance. With `additive` that makes no difference.
- `particles.load("rain.json")` reads the recipe from a file, as in 2D.

## Trails

A `Trail3D` is a ribbon behind the object that it is a child of. Its flat side faces the camera.

```rook
import game
import game.graphics as gfx
import three
import three.mesh as mesh
import three.particles as particles
import three.scene as scene

class Orbit extends App {
    var world: scene.World = scene.World()
    var ball: scene.Node3D = scene.Node3D()
    var time: Float = 0

    override fn init() {
        this.ball = this.world.addChild(mesh.sphere(16, 10))
        this.ball.scale = Vec3(0.4, 0.4, 0.4)
        let trail = particles.Trail3D()
        trail.lifetime = 0.9
        trail.width = 0.3
        trail.color = gfx.Color(0xffd98a)
        trail.endColor = gfx.Color(0xff5d3d, 0)
        this.ball.addChild(trail)
    }

    override fn update(dt: Float) {
        this.time += dt * 3
        this.ball.position = Vec3(cos(this.time) * 2, 1, sin(this.time) * 2)
        this.world.update(dt)
    }

    override fn draw() {
        clear(0)
        this.world.draw()
    }
}

fn main() { run(Orbit(), 640, 360, "Orbit", 2) }
```
