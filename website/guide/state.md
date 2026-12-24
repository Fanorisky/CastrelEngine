# States, clocks and pools

`game.state` has small helpers for logic that most games need.

## State machines

An enemy that patrols, chases and rests is easier to follow when it is always in exactly one state.

<LiveSample id="state-machine" />

```rook
import game.state as state

enum Mood { Patrol, Chase, Rest }

fn main() {
    let brain = state.StateMachine<Mood>(Mood.Patrol)
    brain.changed.connect(fn(mood: Mood) {
        match mood {
            Chase => print("I see you!")
            _ => {}
        }
    })
    brain.change(Mood.Chase)
    for i in 0..180 {
        brain.update(1.0 / 60)
        if brain.current == Mood.Chase && brain.elapsed > 2 { brain.change(Mood.Rest) }
    }
    assert(brain.current == Mood.Rest && brain.previous == Mood.Chase, "tired")
}
```

`current` and `previous` hold the states. `elapsed` counts the seconds since the last change, as long as you call `update(dt)`. `changed` is a [signal](/guide/signals) that fires after each change.

## Clocks

| Class | Use |
| --- | --- |
| `Countdown` | `start(seconds)`, then `update(dt)` returns `true` on the one step that reaches zero |
| `Cooldown` | A countdown with `trigger(seconds)`, which returns `true` only when the last one is over |
| `Stopwatch` | `start()`, `stop()`, `reset()`, `update(dt)` and `elapsed` |

```rook
import game
import game.state as state

class Game extends App {
    var gun: state.Cooldown = state.Cooldown()
    var round: state.Countdown = state.Countdown()
    var shots: Int = 0

    override fn init() { this.round.start(60) }

    override fn update(dt: Float) {
        this.gun.update(dt)
        if down("space") && this.gun.trigger(0.2) { this.shots += 1 }
        if this.round.update(dt) { print("time is up") }
    }

    override fn draw() {
        clear(0x171633)
        text("${int(ceil(this.round.remaining))} S   ${this.shots} SHOTS", 10, 10, 0xffffff, 1)
    }
}

fn main() { run(Game(), 320, 180, "Clocks", 3) }
```

Holding **Space** fires five times per second.

## Object pools

A pool hands out used objects again. That avoids creating hundreds of short-lived objects per second, such as bullets.

<LiveSample id="shooting" />

```rook
import game.state as state

class Bolt {
    var x: Float = 0
    var y: Float = 0
}

fn main() {
    let pool = state.Pool<Bolt>(fn() -> Bolt { return Bolt() }, 32)
    let bolt = pool.acquire()
    bolt.x = 40
    pool.release(bolt)
    assert(pool.available() == 1, "ready for reuse")
    let next = pool.acquire()
    next.x = 0
}
```

The second argument is how many unused objects to keep. An object keeps its old values, so set all fields after `acquire`. Never use an object after you released it.

Pools matter for large numbers of objects. Measure with the [profiler](/guide/debugging#find-slow-code) before adding one.

`SceneStack` is in this module too. See [scenes](/guide/scenes#a-stack-of-scenes).
