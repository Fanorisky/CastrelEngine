# 2D camera

`Camera2D` shows a part of a large world. It can follow a target, zoom and shake.

<LiveSample id="camera" />

## Follow the player

```rook
import game
import game.camera as camera

class Walk extends App {
    var view: camera.Camera2D = camera.Camera2D(320, 180)
    var player: Vec2 = Vec2(0, 0)

    override fn update(dt: Float) {
        if down("left") { this.player.x -= 140 * dt }
        if down("right") { this.player.x += 140 * dt }
        if pressed("space") { this.view.shake(5, 0.3) }
        this.view.follow(this.player, 5, dt)
        this.view.update(dt)
    }

    override fn draw() {
        clear(0x151a35)
        this.view.begin()
        for i in -20..20 { rect(i * 60, 20, 30, 10, 0x4c5a96) }
        circle(this.player.x, this.player.y, 9, 0xffc766)
        this.view.end()
        text("SPACE TO SHAKE", 8, 8, 0xffffff, 1)
    }
}

fn main() { run(Walk(), 320, 180, "Camera", 3) }
```

The camera's `center` is the world point in the middle of the screen. Everything between `begin` and `end` uses world positions. Draw the score and menus after `end`.

`follow(target, response, dt)` moves the center towards the target. A higher response follows more tightly. 3 is relaxed and 10 is stiff.

| Member | Meaning |
| --- | --- |
| `center` | World position in the middle of the view. Set it to jump |
| `zoom` | 1 is normal, 2 shows things twice as large |
| `rotation` | Turns the picture clockwise around the middle, in radians |
| `viewport(x, y, width, height)` | Show the camera in a part of the canvas |
| `shake(pixels, seconds)` | Shake the view. `update(dt)` must be called |
| `view()` | The visible part of the world as a `Box`. A turned camera returns the box around it |
| `worldToScreen(point)`, `screenToWorld(point)` | Convert positions |

## Click on the world

The mouse position is in canvas pixels. Convert it before comparing it with things in the world.

```rook
import game
import game.camera as camera

test "a click finds the right place" {
    let view = camera.Camera2D(320, 180)
    view.center = Vec2(1000, 500)
    view.zoom = 2
    let place = view.screenToWorld(Vec2(160, 90))
    assert(place == Vec2(1000, 500), "the middle of the screen")
    assert(view.view().w == 160, "zoomed in")
}
```

## Several cameras

Give each camera its own part of the canvas with `viewport`, and draw the world once for each. Nothing leaves its part.

```rook
import game
import game.camera as camera

class Split extends App {
    var left: camera.Camera2D = camera.Camera2D(320, 180)
    var map: camera.Camera2D = camera.Camera2D(320, 180)
    var player: Vec2 = Vec2(0, 0)

    override fn init() {
        this.map.viewport(230, 10, 80, 60)
        this.map.zoom = 0.2
    }

    override fn update(dt: Float) {
        if down("left") { this.player.x -= 140 * dt }
        if down("right") { this.player.x += 140 * dt }
        this.left.follow(this.player, 5, dt)
    }

    fn world() {
        for i in -20..20 { rect(i * 60, 20, 30, 10, 0x4c5a96) }
        circle(this.player.x, this.player.y, 9, 0xffc766)
    }

    override fn draw() {
        clear(0x151a35)
        for view in [this.left, this.map] {
            view.begin()
            this.world()
            view.end()
        }
    }
}

fn main() { run(Split(), 320, 180, "Map", 3) }
```

## Stay inside the level

Clamp the center after `follow` so that the camera stays inside. A level smaller than the view is shown from its top-left corner, and a shake can still show a few pixels past the edge.

```rook
import game
import game.camera as camera

fn keepInside(view: camera.Camera2D, width: Float, height: Float) {
    let halfW = view.width / view.zoom / 2
    let halfH = view.height / view.zoom / 2
    view.center.x = clamp(view.center.x, halfW, max(halfW, width - halfW))
    view.center.y = clamp(view.center.y, halfH, max(halfH, height - halfH))
}

fn main() {
    let view = camera.Camera2D(320, 180)
    view.center = Vec2(0, 0)
    keepInside(view, 960, 180)
    assert(view.center == Vec2(160, 90), "at the left edge")
}
```

## Without zoom

The built-in function `camera(x, y)` shifts everything by whole pixels and needs no object. Reset it with `camera(0, 0)`. The small `Camera` class in `game` wraps it with a `follow` that stays inside the level at once, without smoothing.

## Parallax

Draw distant layers with a smaller shift than the ground, for example `camera(x * 0.3, 0)` for mountains and `camera(x, 0)` for the player's layer.

<LiveSample id="parallax" />
