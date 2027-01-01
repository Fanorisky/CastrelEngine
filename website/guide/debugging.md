# Debugging and hot reload

## Read an error

A runtime error stops the game and prints the message with the path that led to it. The top line is where it happened.

```text
runtime error: index 3 out of bounds for length 1
  at Level.draw (src/level.rk:42:19)
  at Demo.draw (src/main.rk:12:14)
```

On Android and the web, the same text appears in a dialog on screen. [Troubleshooting](/guide/troubleshooting) lists common messages.

## Hot reload

```sh
rook run demo --watch
```

Save a file and the running game picks up the change. The window, objects and score stay as they are.

| Change | Result |
| --- | --- |
| Code inside a function | Active at once |
| An image or sound file | Replaced within a quarter of a second |
| A [shader](/guide/shaders) | Compiled again at once. Shaders that import it follow |
| The start value of a field | Used for new objects only |
| New fields, functions, classes or files | Restart the game |
| A number in [`debug.tune`](#tune-values-while-you-play) | Active at once |
| A 3D model | Restart the game |

When the new code has an error, the message is printed and the last working version keeps running.

The same works on a phone that is connected to your computer, so you can tune touch controls while you hold the game.

```sh
rook run demo --target android --watch
```

## Print and draw

`print` writes to the terminal. For values that change all the time, draw them.

```rook
import game
import game.debug as debug

class Check extends App {
    var body: Box = Box(100, 60, 20, 30)
    var info: debug.Overlay = debug.Overlay()
    var show: Bool = true

    override fn update(dt: Float) {
        if down("right") { this.body.x += 60 * dt }
        if pressed("f3") { this.show = !this.show }
    }

    override fn draw() {
        clear(0x22332f)
        rect(this.body.x, this.body.y, this.body.w, this.body.h, 0xffc766)
        if !this.show { return }
        debug.bounds(this.body, 0xff5d73)
        debug.cross(Vec2(this.body.x, this.body.y), 6, 0xffffff)
        text("X ${int(this.body.x)}", 8, 160, 0xffffff, 1)
        this.info.draw(8, 8)
    }
}

fn main() { run(Check(), 320, 180, "Check", 3) }
```

`Overlay` shows the frame time and draw counts. In 3D, [guides](#guides-in-3d) draw a grid, axes and boxes.

## Tune values while you play

Finding the right jump height means trying many numbers. Wrap a number in `debug.tune` and change it with a slider while the game runs.

```rook
import game
import game.debug as debug

class Jumper extends App {
    var y: Float = 140
    var speed: Float = 0
    var coins: Int = 0

    override fn update(dt: Float) {
        let gravity = debug.tune("gravity", 900, 0, 2000)
        let jump = debug.tune("jump", 320, 100, 600)
        if pressed("space") && this.y >= 140 { this.speed = -jump }
        this.speed += gravity * dt
        this.y = min(140, this.y + this.speed * dt)
        if this.y >= 140 { this.speed = 0 }

        debug.command("coins", fn(args: [String]) {
            this.coins += args.length
            debug.reply("${this.coins} coins")
        })
    }

    override fn draw() {
        clear(debug.tuneColor("sky", 0x336699))
        rect(150, this.y, 20, 20, 0xffc766)
        if debug.tuneBool("grid", false) { line(0, 160, 320, 160, 0xffffff) }
    }
}

fn main() { run(Jumper(), 320, 180, "Jumper", 3) }
```

Start it with `rook run` and press **F1**. On a phone, tap the screen with three fingers at once.

| Function | Control |
| --- | --- |
| `tune(name, value, low, high)` | Slider for a `Float`, from 0 to 1 if you leave out the range |
| `tuneInt(name, value, low, high)` | Slider for whole numbers |
| `tuneBool(name, value)` | Switch |
| `tuneColor(name, value)` | Three sliders for red, green and blue |

Call these where you use the value, every frame. Each name stands for one value. Changed values turn yellow, and a tap on the number brings back the one from the code. **Copy** puts lines such as `debug.tune("jump", 410, 100, 600)` on the clipboard and in the terminal, ready to paste over the old ones.

With `--watch`, your changes stay when the code reloads. If you change the number in the code, that number wins.

### Commands

`debug.command` adds a word that you can type at the top of the panel. The words after it arrive as a list, and quotes keep several words together: `give "iron key" 3`. Call it in `update` too. Check `args.length` before you read from the list. `debug.reply` prints an answer in the panel and the terminal.

Press the up key for earlier commands and Tab to complete a name. While you type, the game gets no keys.

### Who sees the panel

Only games started with `rook run`, and debug packages on Android. Bundles, builds with `--release` and published web pages return the values from the code, so you can leave the calls in. Tests, replays and `--headless` ignore the panel too, unless the environment variable `CASTREL_PANEL` is `1`.

## Step through code

```sh
rook debug demo
```

The debugger stops before the first line and waits for commands.

| Command | Action |
| --- | --- |
| `break 42` | Stop at line 42 of the current file |
| `continue` | Run to the next stop |
| `step`, `next` | Go to the next line, into calls or over them |
| `locals`, `print name` | Show variables |
| `bt` | Show the call stack |
| `clear`, `quit` | Remove all stops, or leave |

## Find slow code

```sh
rook run demo --headless --frames 600 --input play.input --profile
```

`--profile` prints how often each function ran, its number of instructions and its time including the functions it called. Sort by instructions to see where the work is. With bytecode, this flag selects the interpreter so it can count instructions.

For frame timing under the normal JIT, open the performance monitor with F3 or set `CASTREL_DEBUG_REPORT` to a JSON file when launching the game. Compare P99 with your frame budget (16.67 ms at 60 FPS). Look at `collections`, `gcMillis` and `swapMillis` on each slow frame. A collection that took 0.02 ms explains very little of a 30 ms interval. In the editor, `previewReadbacks` counts transfers through the pixel fallback.

In your game, `debug.stats()` returns counters for draws, triangles and uploads. Subtract an older result to get the numbers of one section.

```rook
import game
import game.debug as debug

class Count extends App {
    override fn draw() {
        let before = debug.stats()
        clear(0)
        for i in 0..50 { rect(i * 6, 80, 4, 20, 0xffffff) }
        let used = debug.stats().since(before)
        text("DRAWS ${used.draws}", 8, 8, 0xffffff, 1)
    }
}

fn main() { run(Count(), 320, 180, "Count", 3) }
```

[Performance](/guide/performance) explains what to do with the numbers.

## Guides in 3D

<LiveSample id="guides" />

```rook
import game
import three
import three.debug as debug
import three.mesh as mesh
import three.scene as scene

class Guide extends App {
    var world: scene.World = scene.World()
    var box: scene.Node3D = scene.Node3D()

    override fn init() { this.box = this.world.addChild(mesh.cone(20)) }

    override fn draw() {
        clear(0)
        this.world.draw()
        let guides = debug.Guides(this.world.camera)
        guides.grid(5, 1, 0x4a5478)
        guides.axes(Vec3(), 2)
        guides.bounds(this.box, 0xffffff)
    }
}

fn main() { run(Guide(), 640, 360, "Guides", 2) }
```

## Errors while you type

`rook lsp` is a language server. Any editor that supports the Language Server Protocol can use it for errors, completion, hover text and go to definition. Register the command `rook lsp` for `.rk` files and start it in the project folder.
