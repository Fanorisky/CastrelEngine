# Keyboard and mouse

Input functions are always available and take the name of a key or button. They suit small games and tests. A game for computers, phones and gamepads should ask for [actions](/guide/actions) instead, which can have several inputs each.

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
| A place on the keyboard | `"key.w"`, `"key.a"`, `"key.s"`, `"key.d"` |
| Arrows | `"left"`, `"right"`, `"up"`, `"down"` |
| Common | `"space"`, `"enter"`, `"escape"`, `"tab"`, `"backspace"`, `"delete"` |
| Modifiers | `"shift"`, `"ctrl"`, `"alt"`, or one side as in `"left shift"` |
| Function keys | `"f1"` to `"f12"` |
| Mouse | `"mouse.left"`, `"mouse.middle"`, `"mouse.right"` |
| Click or first finger | `"pointer"`, the same as `"mouse.left"` |
| Android Back | `"back"`, after [`trapBack(true)`](/guide/device#the-back-button) |

Use `"key."` for keys that players find by their place. `down("w")` asks for the letter W, which is somewhere else on a French keyboard. `down("key.w")` asks for the key that has W on a US keyboard, so the four movement keys stay together. Use the plain letter when it stands for a word, such as M for map.

`"mouse1"`, `"mouse2"` and `"mouse3"` are older names for the left, middle and right button and keep working.

`rook check` and your editor warn about a name that no key has, and suggest the nearest one. Names that a program puts together while it runs are not checked, because such a key is just never pressed.

## Long presses

`input.heldFor(name)` returns how many seconds a key, button or finger has been down, or 0.

```rook
import game
import game.input as input

class Charge extends App {
    var power: Float = 0
    override fn update(dt: Float) {
        if released("pointer") { tone(200 + this.power * 600, 0.1) }
        this.power = min(1, input.heldFor("pointer"))
    }
    override fn draw() {
        clear(0x171633)
        rect(60, 84, 200 * this.power, 12, 0xffc766)
    }
}

fn main() { run(Charge(), 320, 180, "Charge", 3) }
```

## The mouse

`mouseX()` and `mouseY()` return the pointer's position on the canvas. `mouseWheelY()` returns how far the wheel turned, with positive numbers for up.

```rook
import game

class Paint extends App {
    var dots: [Vec2] = []
    var size: Float = 6

    override fn update(dt: Float) {
        this.size = clamp(this.size + mouseWheelY(), 2, 30)
        if down("pointer") { this.dots.push(Vec2(mouseX(), mouseY())) }
        if pressed("mouse.right") { this.dots = [] }
    }

    override fn draw() {
        clear(0xf6ecd8)
        for dot in this.dots { circle(dot.x, dot.y, 3, 0xff5d73) }
        circle(mouseX(), mouseY(), this.size, 0x2b2440)
    }
}

fn main() { run(Paint(), 320, 180, "Paint", 3) }
```

On a touch screen, the first finger moves the pointer and presses `"pointer"`. Games played with a click therefore work on phones too.

<LiveSample id="drag" />

## Change the pointer

`input.cursorImage(region, pointX, pointY, scale)` turns a [region](/guide/sprites) of an image into the pointer. The point is the pixel that clicks, such as the tip of an arrow or the middle of a crosshair.

```rook
import game
import game.input as input
import game.sprites as sprites

class Aim extends App {
    var image: Int = 0

    override fn init() {
        this.image = texture("sprites.png")
        input.cursorImage(sprites.Region(this.image, 0, 0, 24, 24), 12, 12, 2)
    }
    override fn update(dt: Float) {
        if pressed("h") { input.cursorShape("hand") }
        if pressed("n") { input.cursorDefault() }
    }
    override fn draw() { clear(0x171633) }
}

fn main() { run(Aim(), 320, 180, "Aim", 3) }
```

- After scaling, the picture can have up to 256 by 256 pixels. `scale` is in pixels of the screen and does not follow the size of the window.
- The system draws the pointer, so it stays smooth even when the game is slow.
- Load the image in `init`, not in a field, because the window has to be open.
- For an animated pointer, call `cursorImage` again when the picture changes, not in every step.
- `cursorShape(name)` shows one of the system: `"default"`, `"text"`, `"wait"`, `"cross"`, `"hand"`, `"move"`, `"forbidden"`, `"resize-x"`, `"resize-y"`, `"resize-down"` or `"resize-up"`.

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
