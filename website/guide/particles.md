# 2D particles

An `Emitter2D` throws out small squares that move, change color and disappear. Use it for sparks, smoke, dust and rain.

<LiveSample id="particles" />

## A steady stream

```rook
import game
import game.graphics as gfx
import game.particles as particles

class Torch extends App {
    var fire: particles.Emitter2D = particles.Emitter2D(7)

    override fn init() {
        this.fire.x = 160
        this.fire.y = 130
        this.fire.rate = 120
        this.fire.lifetime = 0.9
        this.fire.speed = 60
        this.fire.direction = -1.5708
        this.fire.spread = 0.7
        this.fire.size = 6
        this.fire.color = 0xffd27a
        this.fire.endColor = 0xd8315b
    }

    override fn update(dt: Float) { this.fire.update(dt) }

    override fn draw() {
        clear(0x171327)
        gfx.push()
        gfx.blend(gfx.ADD)
        this.fire.draw()
        gfx.pop()
        rect(156, 130, 8, 40, 0x6b4a33)
    }
}

fn main() { run(Torch(), 320, 180, "Torch", 3) }
```

A direction of minus half pi points up. The number passed to `Emitter2D` is a random seed. The same seed gives the same pattern.

## A burst

Leave `rate` at 0 and call `emit(count)` when something happens.

```rook
import game
import game.particles as particles

class Boom extends App {
    var sparks: particles.Emitter2D = particles.Emitter2D(3)

    override fn init() {
        this.sparks.speed = 140
        this.sparks.gravity = 260
        this.sparks.lifetime = 0.8
    }

    override fn update(dt: Float) {
        if pressed("pointer") {
            this.sparks.x = mouseX()
            this.sparks.y = mouseY()
            this.sparks.emit(40)
        }
        this.sparks.update(dt)
    }

    override fn draw() {
        clear(0x171327)
        this.sparks.draw()
    }
}

fn main() { run(Boom(), 320, 180, "Boom", 3) }
```

Particles that are already flying stay where they are when the emitter moves, so one emitter can serve many explosions.

## Settings

| Field | Default | Meaning |
| --- | --- | --- |
| `x`, `y` | 0 | Where new particles appear |
| `rate` | 0 | New particles per second |
| `capacity` | 256 | Most particles alive at once |
| `lifetime` | 0.7 | Seconds until a particle disappears |
| `speed` | 60 | Starting speed. Each particle gets between half and all of it |
| `direction`, `spread` | 0, full circle | Middle and width of the angle, in radians |
| `velocityX`, `velocityY` | 0 | Extra speed for every particle, such as wind |
| `gravity` | 0 | Downward acceleration |
| `size`, `endSize` | 3, 0 | Size at the start and end |
| `color`, `endColor` | white, same | Color at the start and end. Particles always fade out |
| `active` | `true` | `false` stops the stream and lets the rest finish |

`count()` returns how many are alive and `clear()` removes them. For 3D scenes, use [3D particles](/guide/3d-particles).
