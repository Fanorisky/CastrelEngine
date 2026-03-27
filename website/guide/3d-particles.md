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
