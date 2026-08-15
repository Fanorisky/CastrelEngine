# Compressed textures

A picture on the graphics card takes four bytes for each pixel, however small its file is. A texture of 2048 × 2048 pixels needs 16 MB, or 22 MB with the smaller versions that 3D draws from afar. A phone game with a few dozen of them runs out of memory, or gets slow because the card keeps fetching pixels.

Compressed textures stay small on the card. The game reads them faster, and they hold their smaller versions already.

| 2048 × 2048 pixels | Plain | Compressed |
| --- | --- | --- |
| In 2D, without transparency | 16 MB | 2 MB |
| In 2D, with transparency | 16 MB | 4 MB |
| In 3D, without transparency | 22 MB | 2.7 MB |
| In 3D, with transparency | 22 MB | 5.3 MB |

The pictures of the example game Gust go from 28.5 MB to 7.5 MB, and that includes the letters, which stay plain.

## Turn it on

Name the files and folders in `rook.json`:

```json
{
  "name": "demo",
  "entry": "src/main.rook",
  "assets": { "compress": ["models/", "ground.png"], "keep": ["models/sign.png"] }
}
```

The build converts PNG and JPEG files, and the pictures inside GLB files. Your files and the names in your code stay the same. Releases for Android and the web get the format of phones, and desktop bundles get the format of desktops. A browser or driver that cannot read the format still shows the picture. Only the loading takes longer, or the memory stays what it was.

`rook run` uses your original files, so look at a release before you ship it. The settings work with `rook bundle`, and with `rook build --target android` or `web` and `--release`.

::: tip What to compress
Compression changes colors a little, in blocks of 4 × 4 pixels. You will not see it on ground, walls, characters and photos. Leave out pixel art, letters and thin lines on one color.
:::

- The sides of a picture must be multiples of four. The build lists the pictures it had to leave as they are.
- Normal maps of glTF models get a format of their own, which keeps their directions exact.
- HDR panoramas stay as they are.

## See the difference

`debug.textureMemory()` counts the bytes of all loaded pictures on the graphics card.

```rook
import game
import game.assets as assets
import game.debug as debug

fn main() {
    window(320, 180, "Memory", 1)
    let files = assets.AssetManager()
    let before = debug.textureMemory()
    files.texture("sky.png")
    print("sky.png takes ${(debug.textureMemory() - before) / 1024} kB")
}
```

## Load in steps

A large level can start before all of its pictures are there. `stepTextures(kilobytes)` shows a small version of every compressed texture at once. Then each frame sends about that much of the larger versions, the smallest first.

```rook
import game
import game.assets as assets

class Level extends App {
    var files: assets.AssetManager = assets.AssetManager()

    override fn init() {
        assets.stepTextures(512)
        this.files.texture("sky.png")
    }

    override fn draw() {
        clear(0x171633)
        if assets.texturesWaiting() > 0 { text("Sharper soon", 8, 8, 1, 0xffffff) }
    }

    override fn dispose() { this.files.clear() }
}

fn main() { run(Level(), 320, 180, "Steps", 3) }
```

A step is at most 256 kB of a picture, so a smaller number can still send that much. Pictures in 2D also keep their small versions then, which adds a third to their memory. `stepTextures(0)` sends everything at once, as without the setting.

Combine it with [a loading screen](/guide/assets#a-loading-screen): `preload` reads the files in the background, and the steps keep the frame that receives them short.

## Weak devices

`assets.limitTextures(1024)` leaves out all versions with a side longer than 1024 pixels. Each halving takes a quarter of the memory. Offer it as a quality setting, or call it when the game finds a weak device. It also works on textures that are already loaded, and zero brings the full size back.

Sizes in your code do not change: `texture.width()` still gives the size of the file. Pictures that a shader of yours or a tile map uses always keep their full size.
