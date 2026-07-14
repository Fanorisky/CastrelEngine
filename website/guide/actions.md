# Actions and gamepads

An `InputMap` gives a name such as "jump" to any number of keys, buttons and sticks. The game asks for the action and does not care which device was used. This is the best way to read input in a game for several platforms.

<LiveSample id="input-map" />

## Bind actions

```rook
import game
import game.input as input

class Hero extends App {
    var keys: input.InputMap = input.InputMap()
    var x: Float = 160
    var hop: Float = 0

    override fn init() {
        for source in ["space", "pointer", "gamepad.a"] { this.keys.bind("jump", source) }
        this.keys.bindAxis("move", "left", "right")
        this.keys.bindAxis("move", "key.a", "key.d")
        this.keys.bindGamepadAxis("move", 0, "leftx", 1)
    }

    override fn update(dt: Float) {
        this.x += this.keys.axis("move") * 140 * dt
        if this.keys.pressed("jump") { this.hop = 0.3 }
        this.hop = max(0, this.hop - dt)
    }

    override fn draw() {
        clear(0x171633)
        circle(this.x, 120 - this.hop * 100, 10, 0xffc766)
    }
}

fn main() { run(Hero(), 320, 180, "Actions", 3) }
```

| Method | Effect |
| --- | --- |
| `bind(action, source)` | Add a key, a mouse button or `"gamepad.NAME"` of the first gamepad |
| `bindGamepad(action, pad, button)` | Add a button of any gamepad |
| `bindAxis(action, negative, positive)` | Add two keys as minus 1 and plus 1 |
| `bindGamepadAxis(action, pad, axis, scale)` | Add a stick or trigger. A scale of -1 reverses it |
| `down`, `pressed`, `released` | Ask for a button action |
| `heldFor(action)` | Seconds since the action went down, or 0 |
| `axis(action)` | The sum of all bound axes, from -1 to 1 |

The jump also works with a click or a tap, because `"pointer"` is both. The [names of keys](/guide/keyboard-mouse#key-names) such as `"key.a"` stand for a place on the keyboard.

A key name that does not exist prints a warning, because it may come from the settings of a player.

Create one map for the whole game and pass it to your scenes.

## Gamepad names

The names match an Xbox controller. Other controllers are translated by position, so `"a"` is the lower button everywhere.

| Part | Names |
| --- | --- |
| Buttons | `"a"`, `"b"`, `"x"`, `"y"`, `"start"`, `"back"` |
| Shoulders | `"leftshoulder"`, `"rightshoulder"` |
| Stick presses | `"leftstick"`, `"rightstick"` |
| Direction pad | `"dpad_up"`, `"dpad_down"`, `"dpad_left"`, `"dpad_right"` |
| Axes | `"leftx"`, `"lefty"`, `"rightx"`, `"righty"`, `"lefttrigger"`, `"righttrigger"` |

Sticks go from -1 to 1, with positive Y pointing down. Triggers go from 0 to 1. A wrong name stops the game with an error.

`keys.stickDeadzone` ignores small stick movements. It starts at 0.15.

You can also read a gamepad directly with `gamepadCount()`, `gamepadDown(pad, button)`, `gamepadPressed(pad, button)` and `gamepadAxis(pad, axis)`. The first gamepad is 0, and up to 16 are supported.

A gamepad keeps its number until it is unplugged, and the next one takes the lowest free number. `gamepadCount()` is one more than the highest number in use, so a loop from 0 reaches all of them. `input.gamepadConnected(pad)` tells whether one is there.

## Let players choose keys

`rebind` removes everything bound to an action and adds one new source. Store the choice in the [preferences](/guide/save-data#settings-and-records). In a game, create this class in `init()`.

```rook
import game
import game.input as input
import game.save as save

class Controls {
    var keys: input.InputMap = input.InputMap()
    var prefs: save.Preferences

    constructor() {
        this.prefs = save.Preferences("lantern")
        this.keys.bind("jump", this.prefs.getString("jump", "space"))
    }

    fn change(action: String, key: String) {
        this.keys.rebind(action, key)
        this.prefs.setString(action, key)
        this.prefs.save()
    }
}

fn main() {
    window(320, 180, "Controls", 3)
    let controls = Controls()
    controls.change("jump", "up")
    assert(controls.keys.bindingsCount() == 1, "only the new key")
}
```

`unbind(action, source)` removes a single key and `clearAction(action)` all of them.

## Two players

Use one map per player. Bind the first to pad 0 and the second to pad 1, or split the keyboard.

On-screen buttons can be bound too. See [touch](/guide/touch#on-screen-controls).
