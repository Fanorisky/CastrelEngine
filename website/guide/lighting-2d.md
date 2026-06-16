# Light and shadow in 2D

A dark cave with a single lantern needs no 3D. This page builds 2D lighting in three steps. Stop at the first one that looks right for your game.

| Step | Look | Cost |
| --- | --- | --- |
| [Light map](#a-light-map) | Soft pools of light in the dark | Very low |
| [Surface directions](#light-with-direction) | Stones and walls catch the light on the side that faces the lamp | Low |
| [Shadows](#shadows) | Walls block the light, with soft edges | One extra pass |

You can [play Lentera](/showcase#lentera), a small game that uses all three. All steps need [OpenGL](/guide/performance#renderers).

## A light map

Paint the lamps as bright spots on a dark picture, then multiply the game with it. The picture can be small, because light is soft anyway.

```rook
import game
import game.graphics as gfx
import three.effects as effects

class Cave extends App {
    var light: [effects.RenderTarget] = []

    override fn init() {
        if effects.supported() { this.light = [effects.RenderTarget(160, 90)] }
    }

    fn lamp(x: Float, y: Float, radius: Float, color: Int) {
        // Rings that add up give a soft edge.
        for i in 0..12 { gfx.disk(x, y, radius * (1 - i / 12.0), gfx.Color(color, 0.12)) }
    }

    override fn draw() {
        for target in this.light {
            target.begin()
            clear(0x1a1c33)
            gfx.push()
            gfx.blend(gfx.ADD)
            // The map is half as large as the canvas, so halve all positions.
            this.lamp(mouseX() / 2.0, mouseY() / 2.0, 34, 0xffb060)
            this.lamp(125, 60, 20, 0x5080ff)
            gfx.pop()
            target.end()
        }
        clear(0x7a6a58)
        for i in 0..10 { rect(i * 34, 120 - i % 3 * 12, 26, 60, 0x9c8a70) }
        for target in this.light {
            gfx.push()
            gfx.blend(gfx.MULTIPLY)
            target.drawScaled(0, 0, 320, 180)
            gfx.pop()
        }
        text("MOVE THE MOUSE", 8, 8, 0xffffff, 1)
    }

    override fn shutdown() { for target in this.light { target.dispose() } }
}

fn main() { run(Cave(), 320, 180, "Cave", 3) }
```

The first color of the map is the light that is everywhere. Everything drawn after the map, such as the score, stays bright. For flames, add a little noise to the radius in every step.

## Light with direction

A second picture tells which way each pixel faces. It is called a normal map: red is left and right, green is up and down. Many pixel art tools export them. A [shader](/guide/shaders) then compares this direction with the direction of the lamp.

```rksl
// cavelight.rksl
shader CaveLight {
    uniform texture: Sampler2D
    uniform surface: Sampler2D
    uniform size: Vec2 = Vec2(320, 180)
    uniform lamp: Vec2
    uniform radius: Float = 90
    uniform color: Vec3 = Vec3(1, 0.7, 0.4)
    uniform dark: Vec3 = Vec3(0.12, 0.13, 0.22)

    fragment fn main(input: SpriteInput) -> Vec4 {
        let base = sample(texture, input.uv)
        let slope = sample(surface, input.uv).rg * 2 - 1
        let facing = normalize(Vec3(slope, 0.6))
        let line = lamp - input.uv * size
        let near = saturate(1 - length(line) / radius)
        // 20 is the height of the lamp above the picture.
        let angle = saturate(dot(facing, normalize(Vec3(line, 20))))
        return Vec4(base.rgb * (dark + color * angle * near * near * 2), base.a)
    }
}
```

Draw the scene twice: once with the ordinary images into one target, and once with their normal maps into another. Then draw the first target with the shader.

```rook
import game
import game.graphics as gfx
import game.shader as shader
import three.effects as effects

class Wall extends App {
    var colors: [effects.RenderTarget] = []
    var facing: [effects.RenderTarget] = []
    var light: [shader.Shader] = []

    override fn init() {
        if !effects.supported() { return }
        this.colors = [effects.RenderTarget(320, 180)]
        this.facing = [effects.RenderTarget(320, 180)]
        this.light = [shader.load("cavelight.rksl")]
        this.light[0].setTexture("surface", this.facing[0].image())
    }

    // Stands in for your sprites. Each brick is lighter or darker, or faces its edges.
    fn bricks(directions: Bool) {
        for row in 0..12 {
            for col in 0..11 {
                let x = col * 32 - row % 2 * 16
                let y = row * 16
                if !directions { rect(x, y, 31, 15, 0x9c7a60); continue }
                rect(x, y, 31, 15, 0x808000)
                rect(x, y, 31, 2, 0x802000)
                rect(x, y + 13, 31, 2, 0x80e000)
                rect(x, y, 2, 15, 0x208000)
                rect(x + 29, y, 2, 15, 0xe08000)
            }
        }
    }

    override fn draw() {
        clear(0)
        if this.light.length == 0 { this.bricks(false); return }
        this.colors[0].begin()
        clear(0x3a2c26)
        this.bricks(false)
        this.colors[0].end()
        this.facing[0].begin()
        clear(0x808000)
        this.bricks(true)
        this.facing[0].end()

        this.light[0].setVec2("lamp", mouseX(), mouseY())
        gfx.push()
        this.light[0].use()
        blit(this.colors[0].image(), 0, 0, 320, 180, 0, 0, 1, false)
        gfx.pop()
    }

    override fn shutdown() {
        for target in this.colors { target.dispose() }
        for target in this.facing { target.dispose() }
    }
}

fn main() { run(Wall(), 320, 180, "Wall", 3) }
```

`0x808000` faces the player. For more lamps, use arrays such as `uniform lamps: Vec4[4]` with a loop in the shader, and fill them with `setArray`.

## Shadows

A shader finds out whether a wall stands between a pixel and the lamp. Checking every pixel on the way would be slow. Store in a small picture how far each place is from the nearest wall, and the shader can jump that far at once.

1. **When the level loads**, calculate the distance to the nearest wall for a few points in each tile, and store it in a [buffer](/guide/shaders-kernels) or a small render target. This happens once.
2. **For each pixel**, start there and walk toward the lamp. Read the distance and jump that far, until you reach the lamp or the distance is zero. About 16 jumps are enough.
3. **Keep the smallest distance** in relation to the way so far. A path that just missed a wall gives half shadow, so edges become soft without extra work.

The core of the walk in Lentera looks like this.

```text
fn reach(p: Vec2, lamp: Vec2, size: Float) -> Float {
    let line = lamp - p
    let far = length(line)
    let way = line / max(far, 0.01)
    var seen = 1.0
    var at = 1.5
    for i in 0..16 {
        if at >= far - size { break }
        let room = distanceToWall(p + way * at)
        seen = min(seen, (room + 1) * far / (size * at))
        if seen <= 0 { return 0 }
        at += clamp(room * 0.9, 1.5, 24)
    }
    return smoothstep(0, 1, seen)
}
```

Read the complete shaders in [`examples/lentera/assets`](https://github.com/Fanorisky/CastrelEngine/tree/main/examples/lentera/assets). `visible.rksl` holds the shadows, and `cave.rksl` adds the light, water, mist and hot air.

## Keep it fast on phones

- Work at the size of your pixel art, and enlarge at the end. Lentera draws its light at half the canvas size.
- Store the shadows of up to three lamps in the red, green and blue of one target.
- Put effects such as mist behind an [`option`](/guide/shaders-advanced#variants). What is off costs nothing.
- Pictures that you paint only once need [`gfx.restored()`](/guide/effects#render-to-a-texture).
- Let [`quality.Adaptive`](/guide/performance#sharpness-that-adapts) lower the sharpness when a phone is too slow.
