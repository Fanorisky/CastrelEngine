# Passes and pixels

A pass draws a world as plain data instead of light and shadow. Together with access to the pixels, this is what tools need: sprite sheets from 3D models, picking, outlines or tests. Both need [OpenGL](/guide/performance#renderers).

<LiveSample id="passes" />

## Draw a pass

Draw into a [render target](/guide/effects#render-to-a-texture) and start with a transparent picture.

```rook
import game
import three
import three.effects as effects
import three.mesh as mesh
import three.scene as scene

fn main() {
    window(320, 180, "Pass", 2)
    if !effects.supported() { return }
    let world = scene.World()
    world.addChild(mesh.torus(32, 12, 0.1))
    world.camera.orthographicHeight = 1.5
    let target = effects.RenderTarget(100, 100)
    target.begin()
    target.clear(0, 0)
    world.drawPass(scene.NORMAL)
    target.end()
    clear(0x304060)
    blit(target.image(), 0, 0, 100, 100, 110, 40, 1, false)
}
```

`target.image()` with `blit` keeps the empty parts transparent. `target.draw()` copies the whole rectangle as it is.

| Pass | Red, green and blue |
| --- | --- |
| `scene.ALBEDO` | The color of the material and its texture |
| `scene.NORMAL` | The direction of the surface as the camera sees it: red to the right, green up and blue toward the camera. 128 is zero |
| `scene.DEPTH` | The distance from `nearPlane` to `farPlane` as a number from 0 to 0xffffff |
| `scene.MATERIAL_ID` | The number of the material: its index in the file plus 1 |

Every pixel with an object is opaque, and all others keep what they had. Lights, fog, the sky, smooth edges and shaders of materials do not take part. The alpha of masked materials still cuts holes.

`drawPass(pass, true)` reads textures without smoothing. To tell two objects apart in `MATERIAL_ID`, give one of them a `materialOffset`.

Set `orthographicHeight` for a camera without perspective, so that one pixel always covers the same distance. The same scene gives the same bytes on the same computer and driver. Other graphics drivers can differ at the edges.

## Read pixels

`target.pixels()` returns red, green, blue and alpha of each pixel from the top left. The game waits until the GPU is done, so do not read large targets in every frame.

The module `game.image` turns pixels into files and textures.

```rook
import bytes
import game
import game.image as image

fn main() {
    window(64, 64, "Image", 1)
    let values: [Int] = []
    for y in 0..16 { for x in 0..16 { for part in [x * 16, y * 16, 128, 255] { values.push(part) } } }
    match bytes.fromArray(values) {
        Ok(pixels) => {
            let gradient = image.create(16, 16, pixels)
            blit(gradient, 0, 0, 16, 16, 0, 0, 4, false)
            print("${image.encodePng(16, 16, pixels).length} bytes as PNG")
        }
        Err(problem) => print(problem)
    }
}
```

| Function | Effect |
| --- | --- |
| `image.create(width, height, pixels)` | A texture for `blit`, sprites and materials |
| `image.replace(texture, width, height, pixels)` | Give it new pixels |
| `image.encodePng(width, height, pixels)` | The bytes of a PNG file |
| `image.decode(data)` | The `width`, `height` and `pixels` of a PNG, JPEG or Aseprite file, or an error |

These work with both renderers.

## Sprites from a 3D model

The program in `examples/spritebake` uses all of this. It draws every animation of a model as pixel art and packs the pictures into a sheet.

```sh
rook run examples/spritebake --renderer gl -- hero.glb -o assets/hero --directions 4 --pitch 30 --once slash
```

![Pixel art of a small knight that walks and swings a sword, seen from four sides](/media/spritebake.png)

It writes `hero.png` and `hero.json`. The [sheets package](/guide/animation#clips-from-a-file) turns them into animations. Run it without a model to see all options. The shading, palettes and outlines come from the `pixelkit` package, which works on any pixels.
