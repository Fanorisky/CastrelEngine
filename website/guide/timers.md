# Timers and coroutines

`game.tasks` runs code later, repeatedly, or spread over many steps.

<LiveSample id="coroutines" />

## Do something later

Times are counted in simulation steps. With the default loop, 60 steps are one second.

```rook
import game
import game.tasks as tasks

class Game extends App {
    var jobs: tasks.Scheduler = tasks.Scheduler()
    var lamp: Bool = false

    override fn init() {
        this.jobs.every(30, fn() { this.lamp = !this.lamp })
        this.jobs.after(180, fn() { print("three seconds") })
    }

    override fn update(dt: Float) { this.jobs.update() }

    override fn draw() {
        clear(0x171633)
        if this.lamp { circle(160, 90, 20, 0xffe2a8) }
    }
}

fn main() { run(Game(), 320, 180, "Timers", 3) }
```

Nothing happens until you call `update` on the scheduler once per step. Leave out the call while the game is paused, and all timers stop with it.

## Write a sequence

A coroutine is a function that can stop at `yield` and continue in the next step. It turns a cutscene or an enemy pattern into ordinary code from top to bottom.

```rook
import game
import game.tasks as tasks

class Door extends App {
    var jobs: tasks.Scheduler = tasks.Scheduler()
    var height: Float = 80

    override fn init() { this.jobs.start(this.open()) }

    coroutine fn open() {
        for i in 0..60 { yield }
        tone(180, 0.1)
        while this.height > 0 {
            this.height -= 1
            yield
        }
        tone(360, 0.2)
    }

    override fn update(dt: Float) { this.jobs.update() }

    override fn draw() {
        clear(0x171633)
        rect(140, 130 - this.height, 40, this.height, 0x8d6bff)
    }
}

fn main() { run(Door(), 320, 180, "Door", 3) }
```

The coroutine waits one second, opens the door by a pixel per step, and plays a tone at the end.

## Control a task

`after`, `every` and `start` return a `Task`.

| Member | Effect |
| --- | --- |
| `task.cancel()` | Stop it |
| `task.active()` | True until it finishes or is cancelled |
| `task.paused` | Set to `true` to hold it |
| `task.owner`, `task.group` | Names for the calls below |
| `jobs.cancelOwner(owner)` | Cancel all tasks of an owner |
| `jobs.pauseGroup(group, paused)` | Hold or continue a group |
| `jobs.clear()` | Cancel everything |

```rook
import game.tasks as tasks

fn main() {
    let jobs = tasks.Scheduler()
    var shots = 0
    let gun = jobs.every(2, fn() { shots += 1 })
    gun.owner = "boss"
    for i in 0..6 { jobs.update() }
    jobs.cancelOwner("boss")
    for i in 0..6 { jobs.update() }
    assert(shots == 3 && !gun.active(), "stopped")
}
```

A task that is added while the scheduler updates starts with the next step.

For a simple delay inside `update`, a [`Countdown` or `Cooldown`](/guide/state#clocks) is shorter. To move a value smoothly, use a [tween](/guide/tweens).
