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

## Effects with images and gradients

`Effect2D` does more: gradients, sizes that change in steps, images with animation frames, rotation, and shapes to start from. All settings are in its `recipe`.

<LiveSample id="magic" />

```rook
import game
import game.particles as particles

class Bonfire extends App {
    var fire: particles.Effect2D = particles.Effect2D(4)

    override fn init() {
        this.fire.recipe.image = particles.SOFT
        this.fire.recipe.rate = 90
        this.fire.recipe.lifetime = 1.1
        this.fire.recipe.lifetimeVariation = 0.4
        this.fire.recipe.shape = particles.LINE
        this.fire.recipe.width = 36
        this.fire.recipe.direction = -1.5708
        this.fire.recipe.spread = 0.5
        this.fire.recipe.speed = 70
        this.fire.recipe.size = 30
        this.fire.recipe.sizes = [particles.SizeAt(0, 0.4), particles.SizeAt(0.3, 1), particles.SizeAt(1, 0.2)]
        this.fire.recipe.colors = [
            particles.ColorAt(0, "#fff3b0"),
            particles.ColorAt(0.4, "#ff8a2b"),
            particles.ColorAt(1, "#8a1f3d00")
        ]
        this.fire.recipe.additive = true
        this.fire.x = 160
        this.fire.y = 140
    }

    override fn update(dt: Float) { this.fire.update(dt) }

    override fn draw() {
        clear(0x171327)
        this.fire.draw()
    }
}

fn main() { run(Bonfire(), 320, 180, "Bonfire", 3) }
```

| Field of the recipe | Meaning |
| --- | --- |
| `rate`, `burst`, `duration` | Particles per second, how many `restart()` throws at once, and seconds until it stops |
| `capacity`, `lifetime` | Most particles alive at once, and seconds that each lives |
| `shape`, `width`, `height` | Where they start: `POINT`, `LINE`, `BOX`, `DISK` or `RING` |
| `direction`, `spread`, `outward` | The middle and width of the angle, or away from the middle of the shape |
| `speed`, `gravityX`, `gravityY`, `drag` | Starting speed, acceleration, and air that slows them down |
| `pull`, `swirl` | Acceleration towards the emitter and around it |
| `size`, `sizes` | The size, and what it is multiplied with during the life |
| `colors` | Colors during the life, such as `"#ff8800"`, or `"#ff880000"` with an alpha |
| `angle`, `angleSpread`, `spin`, `faceVelocity` | Rotation, or the way that the particle flies |
| `image` | A file, `particles.SOFT` for a round spot, or `""` for squares |
| `columns`, `rows`, `frames`, `framesPerSecond` | Frames in the image, shown `OVER_LIFE`, one at `RANDOM`, or `ANIMATED` |
| `additive` | Adds light, for fire and magic |

`lifetimeVariation`, `speedVariation`, `sizeVariation` and `spinVariation` make particles differ. 0.2 means up to 20 percent more or less.

You can edit a stop directly, even while particles are in flight. For example, `fire.recipe.colors[0].color = "#ffeebb"` changes the start of the gradient on the next draw. The effect keeps the parsed colors for unchanged stops.

`warm(seconds)` runs ahead, so that smoke is already there in the first frame. `turn` rotates the whole effect. `finished()` tells when a burst is over.

## Keep effects in files

Write the recipe as JSON. Only the fields that differ from the defaults are needed:

```json
{
    "burst": 60,
    "lifetime": 0.6,
    "speed": 220,
    "drag": 4,
    "size": 5,
    "colors": [
        { "at": 0, "color": "#ffffff" },
        { "at": 0.5, "color": "#ffd84d" },
        { "at": 1, "color": "#ff4d2b00" }
    ]
}
```

`particles.load("hit.json")` returns the effect. Under `rook run --watch`, it changes in the running game when you save the file. `encode()` turns the recipe of a running effect into such text.

## A trail

`Trail2D` leaves a ribbon behind something that moves:

```rook
import game
import game.graphics as gfx
import game.particles as particles

class Comet extends App {
    var trail: particles.Trail2D = particles.Trail2D()

    override fn init() {
        this.trail.lifetime = 0.6
        this.trail.width = 14
        this.trail.color = gfx.Color(0xffd98a)
        this.trail.endColor = gfx.Color(0xff5d3d, 0)
    }

    override fn update(dt: Float) {
        this.trail.moveTo(mouseX(), mouseY())
        this.trail.update(dt)
    }

    override fn draw() {
        clear(0x171633)
        this.trail.draw()
    }
}

fn main() { run(Comet(), 320, 180, "Comet", 3) }
```

Call `clear()` when the object jumps to another place.
