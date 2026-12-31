# Quick start

This page takes you from an empty folder to a moving square. [Install Castrel](/guide/installation) first.

## Create a game

```sh
rook new demo --game
rook test demo
rook run demo --watch
```

`rook new` writes a small project. `rook test` runs the test that comes with it. `rook run` opens the game, and `--watch` keeps checking the source for changes.

Move the square with **Left** and **Right**. Press **Esc** to close the window.

## Change it while it runs

Leave the game open. In `demo/src/main.rk`, change `90` to `240` in both movement lines and save. The square speeds up without a restart. [Hot reload](/guide/debugging#hot-reload) explains which edits work this way.

## Read the program

Replace the file with this version. It moves in all directions and leaves out the test. New fields and classes need a restart, so close the game and start it again.

```rook
import game

class Demo extends App {
    var x: Float = 152
    var y: Float = 82

    override fn update(dt: Float) {
        if down("left") { this.x -= 90 * dt }
        if down("right") { this.x += 90 * dt }
        if down("up") { this.y -= 90 * dt }
        if down("down") { this.y += 90 * dt }
    }

    override fn draw() {
        clear(0x161328)
        rect(this.x, this.y, 16, 16, 0xff9a6b)
    }
}

fn main() { run(Demo(), 320, 180, "Demo", 3) }
```

- `App` is the base class of a game. Override the parts you need.
- `update(dt)` changes the game. It runs 60 times per second, and `dt` is the length of one step in seconds. Speeds are in pixels per second, so multiply them by `dt`.
- `draw()` paints the current state. It should not change it.
- `run` opens a window with a 320 by 180 canvas, shown at three times its size.
- Colors are `0xRRGGBB` numbers.

## Next steps

Open a [sample](/samples/) and change it, or read how the [example games](/guide/example-games) are built.
