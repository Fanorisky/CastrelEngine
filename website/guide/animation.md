# Animation clips

An `Animator` plays named clips on a [`Sprite2D`](/guide/sprites#sprites-in-a-scene-graph). Use it when a character has several animations, such as standing, running and jumping.

<LiveSample id="animation-clips" />

## Define and play clips

A clip is a name, a list of regions and a speed in frames per second.

```rook
import game
import game.sprites as sprites

class Hero extends App {
    var body: [sprites.Sprite2D] = []
    var anim: [sprites.Animator] = []
    var running: Bool = false

    fn strip(sheet: Int, row: Int, count: Int) -> [sprites.Region] {
        let frames: [sprites.Region] = []
        for i in 0..count { frames.push(sprites.Region(sheet, i * 24, row * 24, 24, 24)) }
        return frames
    }

    override fn init() {
        let sheet = texture("sprites.png")
        let body = sprites.Sprite2D(sprites.Region(sheet, 0, 0, 24, 24))
        body.position = Vec2(124, 54)
        body.scale = Vec2(3, 3)
        let anim = sprites.Animator(body)
        anim.add(sprites.Clip("stand", this.strip(sheet, 0, 1), 1))
        anim.add(sprites.Clip("run", this.strip(sheet, 0, 4), 10))
        anim.play("stand")
        this.body = [body]
        this.anim = [anim]
    }

    override fn update(dt: Float) {
        let moving = down("left") || down("right")
        if moving != this.running {
            this.running = moving
            this.anim[0].play(match moving { true => "run", false => "stand" })
        }
        this.anim[0].update(dt)
    }

    override fn draw() {
        clear(0x2b2352)
        this.body[0].drawTree()
    }
}

fn main() { run(Hero(), 320, 180, "Clips", 3) }
```

`play` starts a clip from its first frame. Call it only when the animation changes, as the `running` field does here. Calling it in every step would freeze the first frame.

## Clips from a file

The `sheets` package takes the frames, times and names from the file that you draw. Add it with `rook add registry:sheets`, and give the names a file of their own:

```rook ignore
import sheets

@generate sheets.aseprite("hero.aseprite")
```

Every tag becomes a field. A name that does not exist is an error while compiling:

```rook ignore
import game.sprites as sprites
import hero as hero
import sheets

fn clip(name: String, source: sheets.Animation, image: Int) -> sprites.Clip {
    let frames: [sprites.Region] = []
    for r in source.frames {
        frames.push(sprites.Region(image, r.x, r.y, r.width, r.height, r.left, r.top, r.fullWidth, r.fullHeight))
    }
    return sprites.Clip(name, frames, 1, source.loop, source.durations)
}

let image = texture(hero.image)
animator.add(clip("walk", hero.animations().walk, image))
```

`durations` holds the seconds of each frame. Without it, a clip shows all frames equally long at its `fps`. `sheets.json("hero.json")` reads the files that Aseprite, TexturePacker and [spritebake](/guide/passes#sprites-from-a-3d-model) export. The [Rook guide](https://fanorisky.github.io/RookLang/documentation/generators.html#sprite-sheets) lists everything in the package.

## Play once

The fourth argument of `Clip` turns looping off. The animator stops on the last frame, and `playing` becomes `false`.

```rook
import game
import game.sprites as sprites

fn main() {
    window(64, 64, "Once", 1)
    let sheet = texture("sprites.png")
    let frames = [sprites.Region(sheet, 0, 0, 24, 24), sprites.Region(sheet, 24, 0, 24, 24)]
    let anim = sprites.Animator(sprites.Sprite2D(frames[0]))
    anim.add(sprites.Clip("open", frames, 10, false))
    anim.play("open")
    for i in 0..30 { anim.update(1.0 / 60) }
    assert(!anim.playing && anim.index == 1, "holds the last frame")
}
```

| Member | Meaning |
| --- | --- |
| `play(name)` | Start a clip |
| `update(dt)` | Advance. Call once per step |
| `speed` | 1 is normal, 2 is twice as fast, 0 stops |
| `playing` | `false` after a clip that does not loop has ended |
| `index` | The current frame, for example to play a step sound |

For one row of frames without names, [`Sprite.animate`](/guide/sprites#a-simple-animated-sprite) is enough. For moving things around, see [tweens](/guide/tweens).
