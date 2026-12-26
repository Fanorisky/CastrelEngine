# Kernels

A kernel calculates on the graphics card without drawing. It changes each element of a buffer, and a shader can then draw them.

This one lets rain fall. The `struct` describes one element, and `main` returns its next state.

```rksl
// fall.rksl
kernel Fall {
    struct Drop { position: Vec2, speed: Float }
    uniform size: Vec2

    compute fn main(drop: Drop, index: Int) -> Drop {
        var next = drop
        next.position.y += drop.speed * engine.delta
        if next.position.y > size.y { next.position.y = 0 }
        return next
    }

    test "a drop falls" {
        size = Vec2(320, 180)
        engine.delta = 0.5
        let after = run([Drop(Vec2(4, 10), 60)])
        assert(after[0].position == Vec2(4, 40))
    }
}
```

The second shader reads the buffer and places each drop.

```rksl
// drops.rksl
shader Drops {
    struct Drop { position: Vec2, speed: Float }
    buffer drops: [Drop]

    vertex fn main(input: SpriteVertex) -> Vec2 {
        return input.position + drops[engine.instance].position
    }
    fragment fn main(input: SpriteInput) -> Vec4 { return input.color }
}
```

The game creates the buffer, runs the kernel once per frame and draws all drops in one call.

```rook
import game
import game.shader as shader

const COUNT = 20000

fn main() {
    window(320, 180, "Rain", 3)
    let fall = shader.load("fall.rksl")
    let look = shader.load("drops.rksl")
    let drops = fall.createBuffer(COUNT)
    let start: [Float] = []
    for i in 0..COUNT {
        for value in [random() * 320, random() * 180, 60 + random() * 90] { start.push(value) }
    }
    drops.write(start)
    fall.setVec2("size", 320, 180)
    look.setBuffer("drops", drops)
    while running() {
        clear(0x101828)
        if shader.supported() { fall.run(drops) }
        look.drawMany(0, COUNT, 1, 4, 0x88bbff)
        present()
    }
}
```

## Calls

| Call | Effect |
| --- | --- |
| `kernel.createBuffer(count)` | Elements for the kernel to change. They start at zero |
| `shader.createBuffer(count, "drops")` | Elements for a `buffer` that the shader or kernel declares |
| `buffer.write(values, first)` | Replace elements, with the numbers of each one after another. A `Bool` is 0 or 1 |
| `buffer.read()` | Copy all elements back. The game waits for the graphics card, so do not call it in every frame |
| `shader.setBuffer("drops", buffer)` | Let a shader or another kernel read the buffer |
| `kernel.run(buffer)` | Change every element once |
| `shader.drawMany(image, count, width, height)` | Draw copies in one call. `engine.instance` is the number of the copy. Image 0 is a plain rectangle |

In 3D, `drawMany` of `GpuScene3D` draws copies of a mesh with the shader of its material.

A kernel can read other buffers and images. It sees every element as it was before `run`, so the order does not matter. An element has room for eight `Vec4`, and a shader reads up to two buffers. Elements outside a buffer read as the nearest one, and `drops.length` is the number of elements.

## Where kernels run

Kernels work in browsers and on Android too. The software renderer runs them on the CPU, which is slow, and does not draw copies. Graphics cards round differently, so do not base the rules of a multiplayer game on the results. When Android discards the graphics of a game in the background, a buffer returns to what the game last wrote.

## Kernels with workgroups

A kernel with a size after `compute` decides itself what to write. It needs OpenGL 4.3 or ES 3.1, which macOS and browsers do not have.

```rksl
// histogram.rksl
kernel Histogram {
    uniform source: Sampler2D
    buffer mut bins: [Int]

    compute(8, 8) fn main(input: ComputeInput) {
        let light = sample(source, input.uv).r
        atomicAdd(bins[int(light * 15.99)], 1)
    }

    test "counts pixels" {
        source = image(2, 1, [Vec4(0), Vec4(1)])
        bins = [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]
        dispatch(8, 8)
        assert(bins[0] == 32 && bins[15] == 32)
    }
}
```

```rook
import game
import game.shader as shader

fn main() {
    shader.enableCompute()
    window(320, 180, "Histogram", 3)
    if !shader.supports("compute") { print("No compute shaders here"); return }
    let count = shader.load("histogram.rksl")
    let bins = count.createBuffer(16)
    count.setTexture("source", texture("sprites.png"))
    count.setBuffer("bins", bins)
    count.dispatch(128, 64)
    print(bins.read()[0])
}
```

Call `enableCompute()` before `window`. Where the driver has no compute shaders, the game opens as usual and `supports("compute")` is `false`. `dispatch(width, height, depth)` runs the kernel for every cell of a grid, in groups of the size you gave.

| In the kernel | |
| --- | --- |
| `input.x`, `input.y`, `input.z`, `input.index`, `input.uv` | The cell, its number and its center from 0 to 1 |
| `input.width`, `input.height`, `input.depth` | The size of the grid |
| `input.group`, `input.local` | The number of the group, and the number within the group |
| `buffer mut name: [Type]` | A buffer to read and write. Up to four buffers |
| `image mut name` | An image to write with `store(name, x, y, color)`. Set it with `setImage`. Up to four |
| `workgroup name: Type` | A variable that the group shares. It starts at zero |
| `barrier()` | Wait until the whole group is here. The grid must then be a multiple of the group size |
| `atomicAdd`, `atomicMin`, `atomicMax`, `atomicAnd`, `atomicOr`, `atomicXor`, `atomicExchange` | Change an `Int` of a buffer or workgroup safely, and return the old value |

`shader.createImage(width, height)` makes an image that a kernel writes and the game draws like a texture. Writes outside a buffer or image do nothing. Each `dispatch` sees everything the one before wrote.

Two cells that write one element without an atomic function give different results on each graphics card. `rkslc test` finds this and stops with `two invocations use one number`. A group has up to 128 cells.

[Swarm](/showcase#swarm) moves a hundred thousand sparks this way, also in your browser.
