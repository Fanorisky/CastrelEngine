# Scenes

A scene is one screen of a game, such as the title, a level or the results. It has its own `update` and `draw`.

<LiveSample id="scenes" />

## Switch between scenes

`App.setScene` leaves the current scene and enters the next one.

```rook
import game

class Title extends Scene {
    var app: App

    override fn update(dt: Float) {
        if pressed("enter") { this.app.setScene(Level(this.app)) }
    }
    override fn draw() {
        clear(0x3a2a6b)
        text("PRESS ENTER", 94, 80, 0xffe2a8, 2)
    }
}

class Level extends Scene {
    var app: App
    var time: Float = 0

    override fn enter() { print("level started") }
    override fn update(dt: Float) {
        this.time += dt
        if this.time > 10 { this.app.setScene(Title(this.app)) }
    }
    override fn draw() {
        clear(0x2f6f73)
        text("TIME ${int(this.time)}", 10, 10, 0xffffff, 1)
    }
    override fn leave() { print("level ended") }
}

class Game extends App {
    override fn init() { this.setScene(Title(this)) }
}

fn main() { run(Game(), 320, 180, "Scenes", 3) }
```

Scenes receive what they need through their constructor. Here that is the app. In a larger game, pass one object that holds shared assets and settings.

## Scene methods

| Method | Called |
| --- | --- |
| `enter()` | When the scene becomes active |
| `update(dt)`, `draw()` | While it is active |
| `pause()`, `resume()` | When another scene covers it, or the window loses and regains focus |
| `resize(width, height)` | When the window size changes. The numbers are the window's, not the canvas's |
| `leave()` | When it stops being active |
| `dispose()` | After `leave()`. Release assets here |

A scene that has been left is also disposed. Create a new object to show it again.

## A stack of scenes

`state.SceneStack` keeps scenes on top of each other. Push a pause menu over a level and pop it to continue where the player stopped.

```rook
import game
import game.state as state

class Level extends Scene {
    var stack: state.SceneStack
    var x: Float = 0

    override fn update(dt: Float) {
        this.x = this.x + 40 * dt
        if pressed("p") { this.stack.push(Pause(this.stack, this)) }
    }
    override fn draw() {
        clear(0x2f6f73)
        circle(this.x, 90, 10, 0xffd27a)
    }
}

class Pause extends Scene {
    var stack: state.SceneStack
    var below: Scene

    override fn update(dt: Float) {
        if pressed("p") { this.stack.pop() }
    }
    override fn draw() {
        this.below.draw()
        rect(80, 60, 160, 60, 0x101a24)
        text("PAUSED", 124, 83, 0xffffff, 2)
    }
}

class Game extends App {
    override fn init() {
        let stack = state.SceneStack()
        stack.push(Level(stack))
        this.setScene(stack)
    }
}

fn main() { run(Game(), 320, 180, "Pause", 3) }
```

The stack is a scene itself, so the app needs no other code. Only the top scene updates and draws. `Pause` draws the level below it first to keep it visible.

| Method | Effect |
| --- | --- |
| `push(scene)` | Pause the top scene and put another on it |
| `pop()` | Remove the top scene and resume the one below |
| `replace(scene)` | Swap the top scene |
| `fade(scene, seconds, rgb)` | Replace the top scene behind a fade through a color |
| `transitioning()` | True during a fade |
| `current()`, `length()` | The top scene and the number of scenes |
| `clear()` | Remove every scene |

Check `transitioning()` before you call `fade`. Starting a second fade during the first is an error. The scenes keep updating while the screen fades.

See [`SceneStack`](/api/reference/game-state/SceneStack) in the API reference.
