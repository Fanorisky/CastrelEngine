# Loading assets

Put images, sounds, fonts and models in the project's `assets` folder and refer to them by their path inside it.

| Kind | Formats |
| --- | --- |
| Images | PNG, JPEG and [Aseprite](/guide/sprites#aseprite-files), up to 8192 pixels per side |
| Sound and music | WAV and Ogg Vorbis, mono or stereo |
| Fonts | TrueType and OpenType |
| Models | OBJ, glTF 2.0 and GLB |
| Data | JSON up to 16 MiB, and any UTF-8 text |
| Shaders | [RKSL](/guide/shaders) |

## Files for the examples

The programs in this documentation use files from the example games. To run them in your own project, copy what you need from the [examples folder](https://github.com/Fanorisky/CastrelEngine/tree/main/examples) into `assets`.

| File | Folder |
| --- | --- |
| `sprites.png`, `tiles.png`, `sky.png`, `hills.png`, `chime.wav`, `theme.wav`, `DejaVuSans.ttf`, `hamlet.glb`, `evening.png` | `examples/shared` |
| `cube.obj` | `examples/gpu-scene/assets` |
| `hero.glb` | `examples/spritebake/assets` |

Or change the file name in the program to one of yours.

## The short way

Small games can load a file when they need it. The result stays in memory until the game ends, and loading the same path again returns the same handle.

```rook
import game
import game.audio as audio

class Game extends App {
    var hero: Int = 0
    var chime: audio.Sound = audio.Sound(0)

    override fn init() {
        this.hero = texture("sprites.png")
        this.chime = audio.load("chime.wav")
    }

    override fn update(dt: Float) {
        if pressed("space") { this.chime.play() }
    }

    override fn draw() {
        clear(0x171633)
        blit(this.hero, 0, 0, 24, 24, 136, 66, 2, false)
    }
}

fn main() { run(Game(), 320, 180, "Assets", 3) }
```

`rook check` finds wrong names before the game runs, and so do `build`, `bundle` and `test`:

```text
src/main.rk:9:29: error: asset "sprite.png" does not exist. Did you mean "sprites.png"?
```

It also reports `Sprites.png` for a file named `sprites.png`, which works on Windows and fails on Android. `rook run` prints a warning instead and starts anyway. Names that the game puts together while it runs, such as `"level${n}.json"`, are not checked. A missing file then stops the game with `asset unavailable` and the folder that was searched.

## A loading screen

An `AssetManager` can load in the background. `preload` returns a ticket at once, and the game keeps drawing until every ticket is ready.

```rook
import game
import game.assets as assets

class Loading extends App {
    var files: assets.AssetManager = assets.AssetManager()
    var wanted: [assets.Ticket] = []
    var pictures: [assets.Texture2D] = []

    override fn init() {
        for name in ["sky.png", "hills.png", "tiles.png"] {
            this.wanted.push(this.files.preload(assets.TEXTURE, name))
        }
    }

    override fn update(dt: Float) {
        for ticket in this.wanted { assert(ticket.error() == "", ticket.error()) }
        if this.pictures.length > 0 || !this.files.ready() { return }
        for ticket in this.wanted { this.pictures.push(ticket.texture()) }
    }

    override fn draw() {
        clear(0x171633)
        if this.pictures.length == 0 {
            var done = 0
            for ticket in this.wanted { if ticket.ready() { done += 1 } }
            rect(60, 88, 200.0 * done / this.wanted.length, 4, 0xffc766)
            return
        }
        this.pictures[0].draw(0, 0, 1)
        this.pictures[1].draw(0, 0, 1)
    }

    override fn dispose() { this.files.clear() }
}

fn main() { run(Loading(), 320, 180, "Loading", 3) }
```

The kinds are `TEXTURE`, `SOUND`, `MUSIC`, `FONT`, `JSON`, `MESH` and `SHADER`. Turn a finished ticket into a usable object with `texture()`, `sound()`, `music()`, `font(pixels)`, `json()`, `mesh()` or `shader()`. Calling one of these on an unfinished ticket waits for it.

A broken file never becomes ready. Check `ticket.error()`, which is empty when all is well. The terminal shows the error too. In a browser, preloading works the same way but the decoding happens at once.

## Release what a level used

Give each level its own manager. `files.clear()` in the level's `dispose` releases everything it loaded. A file that another manager still uses stays in memory.

```rook
import game
import game.assets as assets

fn main() {
    window(320, 180, "Release", 1)
    let menu = assets.AssetManager()
    let level = assets.AssetManager()
    menu.texture("sky.png")
    level.texture("sky.png")
    level.texture("hills.png")
    assert(assets.cached() == 2, "sky is shared")
    level.clear()
    assert(assets.cached() == 1, "the menu keeps sky")
}
```

Do not use anything a manager loaded, including music and JSON, after it was cleared. Meshes are an exception, because each mesh holds its own reference.

| Method | Effect |
| --- | --- |
| `texture(path)`, `sound(path)`, `music(path)`, `font(path, pixels)`, `mesh(path)`, `json(path)`, `shader(path)` | Load now and return the object |
| `preload(kind, path)` | Load in the background and return a ticket |
| `ready()` | True when every ticket is ready |
| `unload(kind, path)` | Release one reference to a file |
| `reloadChanged()` | Load files again that changed on disk |
| `clear()` | Release everything |

## Read a JSON file

For lists of items, enemies or levels, use a [data table](/guide/tables), which is checked before the game runs. For other JSON, read single values by their path. A path that starts with `/` reaches into nested data. The last argument is returned when the value is missing or has another type.

```json
{ "name": "Harbor", "start": { "x": 40, "y": 96 }, "enemies": [3, 5, 8] }
```

```text
let level = files.json("harbor.json")
let x = level.getInt("/start/x", 0)
let first = level.getInt("/enemies/0", 1)
```

## Read a text file

`assets.readText(path)` returns the contents of a UTF-8 file in the `assets` folder. Use it for formats that a package reads, or for your own. `assets.textFile(path)` returns a `TextFile`, whose `read()` gives the newest contents and whose `revision()` counts up when the file changes during `rook run --watch`.

## Use another folder

A tool can also read the assets of a folder that is not its own. After `assets.mount("level", "/home/me/game/assets")`, the picture `sky.png` in that folder is `"level:sky.png"` everywhere a path to an asset goes. The name needs two letters or more, and paths cannot leave the folder.

## See changes while the game runs

With `rook run --watch`, changed images, sounds, fonts, shaders and data tables are replaced in the running game. If the new file is broken, the old one stays and the terminal says why.
