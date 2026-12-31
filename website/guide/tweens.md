# Tweens and timelines

A tween changes a number from one value to another over a set time. Use it for doors, menus that slide in, and fades.

<LiveSample id="tweens" />

## One value

```rook
import game
import game.animation as animation

class Slide extends App {
    var x: animation.Tween = animation.Tween(-80, 120, 0.6)

    override fn init() {
        this.x.easing = animation.OUT_BACK
        this.x.completed.connect(fn(value: Float) { tone(440, 0.1) })
    }

    override fn update(dt: Float) {
        this.x.update(dt)
        if pressed("space") { this.x.reset() }
    }

    override fn draw() {
        clear(0x171633)
        rect(this.x.value, 70, 80, 40, 0xff9a6b)
    }
}

fn main() { run(Slide(), 320, 180, "Slide", 3) }
```

`Tween(from, to, seconds)` starts right away and moves when you call `update`. Read the current number from `value`.

| Member | Meaning |
| --- | --- |
| `easing` | The curve, from the table below |
| `done()` | True at the end or after `cancel()` |
| `reset()` | Start again |
| `cancel()` | Stop at the current value |
| `changed`, `completed` | [Signals](/guide/signals) for every step and for the end |

## Easing curves

| Constant | Movement |
| --- | --- |
| `LINEAR` | Constant speed. The default |
| `IN_QUAD`, `IN_CUBIC` | Starts slowly. Cubic is stronger |
| `OUT_QUAD`, `OUT_CUBIC` | Ends slowly. A good choice for menus |
| `SMOOTH`, `IN_OUT_SINE` | Slow at both ends |
| `OUT_BACK` | Goes a little too far and comes back |

## Several steps with a timeline

A `Timeline` plays tweens one after another, side by side, with pauses and callbacks between them.

<LiveSample id="timeline" />

```rook
import game
import game.animation as animation

class Intro extends App {
    var drop: animation.Tween = animation.Tween(-30, 90, 0.5)
    var grow: animation.Tween = animation.Tween(10, 40, 0.4)
    var fade: animation.Tween = animation.Tween(0, 180, 0.4)
    var show: animation.Timeline = animation.Timeline()

    override fn init() {
        this.show.then(this.drop)
            .call(fn() { tone(392, 0.1) })
            .then(this.grow).together(this.fade)
            .delay(1)
            .call(fn() { print("start the game") })
    }

    override fn update(dt: Float) { this.show.update(dt) }

    override fn draw() {
        clear(0x20183a)
        rect(160 - this.fade.value / 2, 150, this.fade.value, 3, 0xffffff)
        circle(160, this.drop.value, this.grow.value, 0xffc766)
    }
}

fn main() { run(Intro(), 320, 180, "Intro", 3) }
```

| Method | Effect |
| --- | --- |
| `then(tween)` | Play after everything so far |
| `together(tween)` | Play at the same time as the tween before it |
| `delay(seconds)` | Wait |
| `call(f)` | Call a function |
| `paused` | Set to `true` to hold the timeline |
| `done()`, `cancel()` | Check for the end, or stop and empty it |

Update the timeline only. It updates its tweens itself.

`Sequence` and `Parallel` are simpler. They play a list of tweens in a row or at once, without separate pauses or callback stages. If a tween callback clears a `Sequence` and adds new tweens, they start on the next update. For sequences with conditions and loops, write a [coroutine](/guide/timers#write-a-sequence).
