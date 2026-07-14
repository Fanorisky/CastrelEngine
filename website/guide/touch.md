# Touch

There are three ways to use a touch screen. Pick the simplest one that fits.

1. **As a mouse.** The first finger moves the pointer and presses `"pointer"`, just like the left mouse button. Games with one button need nothing else.
2. **On-screen controls.** `game.touchpad` has buttons and sticks for games made for a gamepad.
3. **Every finger.** `game.touch` reports up to ten touches for your own gestures.

## On-screen controls

Bind the controls to the same [actions](/guide/actions) as the keyboard. The rest of the game stays unchanged.

```rook
import game
import game.input as input
import game.touchpad as touchpad

class Runner extends App {
    var keys: input.InputMap = input.InputMap()
    var stick: touchpad.VirtualStick = touchpad.VirtualStick(44, 136, 28)
    var jump: touchpad.VirtualButton = touchpad.VirtualButton(280, 140, 22, "JUMP")
    var x: Float = 160

    override fn init() {
        let stick = this.stick
        this.keys.bind("jump", "space")
        this.keys.bindSource("jump", this.jump)
        this.keys.bindAxis("move", "left", "right")
        this.keys.bindAxisSource("move", fn() -> Float { return stick.axisX() })
    }

    override fn update(dt: Float) {
        this.stick.update()
        this.jump.update()
        this.x += this.keys.axis("move") * 120 * dt
        if this.keys.pressed("jump") { tone(440, 0.05) }
    }

    override fn draw() {
        clear(0x171633)
        circle(this.x, 90, 10, 0xfee08c)
        if touchpad.available() { this.stick.draw(); this.jump.draw() }
    }
}

fn main() { run(Runner(), 320, 180, "Runner", 3) }
```

Update each control once per step, before you read the actions. `available()` is true when there is a touch screen, so desktop players do not see the controls. To try them with the mouse, draw them without this check.

| Member | Meaning |
| --- | --- |
| `place(x, y, radius)` | Move or resize a control |
| `axisX()`, `axisY()` | Stick position from -1 to 1. Positive Y is down |
| `down()`, `pressed()`, `released()` | State of a button |
| `color`, `alpha` | Look of the control |
| `enabled` | `false` turns it off |
| `reset()` | Let go, for example when a scene hides the controls |

Phones differ in shape. Place the controls relative to the [safe area](/guide/window#keep-clear-of-the-notch) every frame when you use the `"expand"` scale mode.

## Read every finger

```rook
import game
import game.touch as touch

class Fingers extends App {
    var fingers: [touch.Touch] = []

    override fn update(dt: Float) {
        this.fingers = touch.touches()
        for finger in this.fingers {
            if finger.pressed { tone(300 + finger.id * 80, 0.05) }
        }
    }

    override fn draw() {
        clear(0x171633)
        for finger in this.fingers {
            line(finger.startX, finger.startY, finger.x, finger.y, 0x8d6bff)
            circle(finger.x, finger.y, 18, 0xffc766)
        }
        text("${touch.count()} FINGERS", 10, 10, 0xffffff, 1)
    }
}

fn main() { run(Fingers(), 320, 180, "Fingers", 3) }
```

| Field | Meaning |
| --- | --- |
| `id` | Stays the same until the finger lifts. It can be reused later |
| `x`, `y` | Position on the canvas |
| `startX`, `startY` | Where the finger came down |
| `pressed`, `held`, `released` | A lifted finger is listed one last time with `released` |

## Recognize a swipe

Compare the end of a touch with its start.

```rook
import game
import game.touch as touch

class Swipes extends App {
    var last: String = "SWIPE"

    fn direction(finger: touch.Touch) -> String {
        let dx = finger.x - finger.startX
        let dy = finger.y - finger.startY
        if abs(dx) < 30 && abs(dy) < 30 { return "TAP" }
        if abs(dx) > abs(dy) { return match dx > 0 { true => "RIGHT", false => "LEFT" } }
        return match dy > 0 { true => "DOWN", false => "UP" }
    }

    override fn update(dt: Float) {
        for finger in touch.touches() {
            if finger.released { this.last = this.direction(finger) }
        }
    }

    override fn draw() {
        clear(0x171633)
        text(this.last, 20, 80, 0xffffff, 2)
    }
}

fn main() { run(Swipes(), 320, 180, "Swipe", 3) }
```

You can test touch input without a phone by [recording it in a replay](/guide/testing#touch-and-other-input).

## Tilt and shake

`game.motion` tells how the player holds and moves a phone or tablet. `pull()` is the force that things on the screen feel, in units of gravity: `x` to the right, `y` down and `z` into the screen. An upright device at rest gives 0, 1, 0. Shaking it adds to the values, so a ball that follows `pull()` rolls and bounces as if it were inside the device.

```rook
import game
import game.motion as motion

class Marble extends App {
    var place: Vec2 = Vec2(160, 90)
    var speed: Vec2 = Vec2()

    override fn update(dt: Float) {
        let pull = motion.pull()
        this.speed.x = (this.speed.x + pull.x * 600 * dt) * 0.98
        this.speed.y = (this.speed.y + pull.y * 600 * dt) * 0.98
        this.place.x = clamp(this.place.x + this.speed.x * dt, 10.0, 310.0)
        this.place.y = clamp(this.place.y + this.speed.y * dt, 10.0, 170.0)
    }

    override fn draw() {
        clear(0x171633)
        circle(this.place.x, this.place.y, 10, 0xfee08c)
        if !motion.available() { text("No motion sensor", 8, 8, 0xffffff, 1) }
    }
}

fn main() { run(Marble(), 320, 180, "Marble", 3) }
```

The directions follow the screen when it rotates. Android phones have the sensor and need no permission for it. The browsers of Android phones have it too, on pages served over `https://`. Desktops and iPhones always give 0, 1, 0, so offer another control there. `motion.available()` tells whether the values are real.
