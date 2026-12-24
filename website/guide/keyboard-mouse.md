# Keyboard and mouse

Input functions are always available and take the name of a key or button.

## Held, pressed, released

```rook
import game

class Player extends App {
    var x: Float = 160
    var shots: Int = 0

    override fn update(dt: Float) {
        if down("left") { this.x -= 120 * dt }
        if down("right") { this.x += 120 * dt }
        if pressed("space") { this.shots += 1 }
        if released("space") { tone(200, 0.05) }
    }

    override fn draw() {
        clear(0x171633)
        circle(this.x, 90, 10, 0x6fe0c0)
        text("SHOTS ${this.shots}", 10, 10, 0xffffff, 1)
    }
}

fn main() { run(Player(), 320, 180, "Keys", 3) }
```

| Function | True |
| --- | --- |
| `down(name)` | As long as the key is held |
| `pressed(name)` | In the one step when it goes down |
| `released(name)` | In the one step when it goes up |

Read input in `update`. In `draw`, a press could be missed or seen twice.

## Key names

Names ignore upper and lower case. They follow the letters on the player's keyboard layout.

| Keys | Names |
| --- | --- |
| Letters and digits | `"a"`, `"7"` |
| Arrows | `"left"`, `"right"`, `"up"`, `"down"` |
| Common | `"space"`, `"enter"`, `"escape"`, `"tab"`, `"backspace"`, `"delete"` |
| Modifiers | `"left shift"`, `"right shift"`, `"left ctrl"`, `"left alt"` |
| Function keys | `"f1"` to `"f12"` |
| Mouse | `"mouse1"` left, `"mouse2"` middle, `"mouse3"` right |
| Android Back | `"back"`, after [`trapBack(true)`](/guide/device#the-back-button) |

An unknown key name is never pressed and gives no error, so check the spelling when a key does nothing.

## The mouse

`mouseX()` and `mouseY()` return the pointer's position on the canvas. `mouseWheelY()` returns how far the wheel turned, with positive numbers for up.

```rook
import game

class Paint extends App {
    var dots: [Vec2] = []
    var size: Float = 6

    override fn update(dt: Float) {
        this.size = clamp(this.size + mouseWheelY(), 2, 30)
        if down("mouse1") { this.dots.push(Vec2(mouseX(), mouseY())) }
        if pressed("mouse3") { this.dots = [] }
    }

    override fn draw() {
        clear(0xf6ecd8)
        for dot in this.dots { circle(dot.x, dot.y, 3, 0xff5d73) }
        circle(mouseX(), mouseY(), this.size, 0x2b2440)
    }
}

fn main() { run(Paint(), 320, 180, "Paint", 3) }
```

On a touch screen, the first finger moves the pointer and presses `"mouse1"`. Games played with a click therefore work on phones too.

<LiveSample id="drag" />

## Hide or capture the pointer

`input.cursor(visible, relative)` controls the pointer. Relative mode locks it in the window and is meant for first-person cameras. Read the movement with `mouseDeltaX()` and `mouseDeltaY()`.

```rook
import game
import game.input as input

class Look extends App {
    var yaw: Float = 0

    override fn init() { input.cursor(false, true) }
    override fn update(dt: Float) {
        this.yaw += input.mouseDeltaX() * 0.005
        if pressed("m") { input.cursor(true, false) }
    }
    override fn draw() {
        clear(0x171633)
        line(160, 90, 160 + sin(this.yaw) * 50, 90 - cos(this.yaw) * 50, 0xffffff)
    }
}

fn main() { run(Look(), 320, 180, "Look", 3) }
```

For controls that the player can change, or that also work with a gamepad, use [actions](/guide/actions).
