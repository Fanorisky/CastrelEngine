# From an idea to Google Play

This page builds a whole phone game: a marble that you tilt over a table to collect coins before the time runs out. It takes one file and no images. You play it on the computer first, then on a phone, and end with the file that Google Play accepts.

## 1. Start with the rules

```sh
rook new marbles --game
```

Put the rules into a class that draws nothing. It is easy to test, and the screen can change later without breaking it. Replace `marbles/src/main.rook` with this program. The rest of the page explains it.

```rook
import game
import game.display as display
import game.graphics as gfx
import game.input as input
import game.math as math
import game.motion as motion
import game.save as save
import game.system as system

const RADIUS = 9
const ROUND = 30

class Table {
    var width: Float = 320
    var height: Float = 180
    var place: Vec2 = Vec2(160, 90)
    var speed: Vec2 = Vec2()
    var coin: Vec2 = Vec2(80, 60)
    var score: Int = 0
    var left: Float = ROUND
    var hit: Bool = false
    private var dice: math.RandomStream = math.RandomStream(7)

    fn step(pullX: Float, pullY: Float, dt: Float) {
        this.hit = false
        if this.over() { return }
        this.left -= dt
        this.speed.x = (this.speed.x + pullX * 700 * dt) * 0.985
        this.speed.y = (this.speed.y + pullY * 700 * dt) * 0.985
        this.place.x += this.speed.x * dt
        this.place.y += this.speed.y * dt
        if this.place.x < RADIUS || this.place.x > this.width - RADIUS { this.speed.x *= -0.5 }
        if this.place.y < RADIUS || this.place.y > this.height - RADIUS { this.speed.y *= -0.5 }
        this.place.x = clamp(this.place.x, RADIUS, this.width - RADIUS)
        this.place.y = clamp(this.place.y, RADIUS, this.height - RADIUS)
        if Vec2(this.place.x - this.coin.x, this.place.y - this.coin.y).length() < RADIUS + 6 {
            this.hit = true
            this.score += 1
            this.coin = Vec2(20 + this.dice.nextFloat() * (this.width - 40),
                             30 + this.dice.nextFloat() * (this.height - 50))
        }
    }

    fn over() -> Bool { return this.left <= 0 }
}

class Marbles extends App {
    var table: Table = Table()
    var flat: Float = 0
    var waiting: Bool = true
    var best: [save.Preferences] = []

    override fn init() {
        gfx.scaleMode("expand")
        input.trapBack(true)
        this.best = [save.Preferences("marbles")]
        this.table = Table(canvasWidth(), canvasHeight())
    }

    fn go() {
        if this.table.over() { this.table = Table(canvasWidth(), canvasHeight()) }
        this.waiting = false
        // The way the player holds the phone now counts as level.
        this.flat = motion.pull().y
    }

    override fn resize(width: Int, height: Int) {
        this.table.width = width
        this.table.height = height
    }

    override fn pause() { this.waiting = true }

    override fn update(dt: Float) {
        if pressed("back") {
            if this.waiting { quit() }
            this.waiting = true
            return
        }
        let tapped = pressed("pointer") || pressed("space")
        if this.waiting || this.table.over() {
            if tapped { this.go() }
            return
        }
        var x = 0.0
        var y = 0.0
        if motion.available() {
            x = motion.pull().x
            y = motion.pull().y - this.flat
        }
        if down("left") { x -= 0.5 }
        if down("right") { x += 0.5 }
        if down("up") { y -= 0.5 }
        if down("down") { y += 0.5 }
        this.table.step(x, y, dt)
        if this.table.hit {
            tone(660 + this.table.score * 20, 0.06)
            system.vibrate(0.03, 0.5)
        }
        if this.table.over() && this.table.score > this.best[0].getInt("best", 0) {
            this.best[0].setInt("best", this.table.score)
            this.best[0].save()
        }
    }

    override fn draw() {
        clear(0x1d2b3a)
        let table = this.table
        gfx.disk(table.coin.x, table.coin.y, 6, gfx.Color(0xffd34d))
        gfx.disk(table.place.x + 2, table.place.y + 3, RADIUS, gfx.Color(0x000000, 0.35))
        gfx.disk(table.place.x, table.place.y, RADIUS, gfx.Color(0xd9e4f0))
        // Stay clear of the notch and round corners.
        let safe = display.safeArea()
        text("${table.score}", safe.x + 8, safe.y + 8, 0xffffff, 2)
        text("${int(ceil(max(table.left, 0)))}", safe.x + safe.w - 30, safe.y + 8, 0xffd34d, 2)
        if this.waiting { text("TAP TO PLAY", canvasWidth() / 2 - 33, 90, 0xffffff, 1) }
        else if table.over() {
            text("BEST ${this.best[0].getInt("best", 0)}", canvasWidth() / 2 - 24, 80, 0xffffff, 1)
            text("TAP TO PLAY AGAIN", canvasWidth() / 2 - 51, 96, 0xffffff, 1)
        }
    }
}

fn main() {
    let config = GameConfig(320, 180, "Marbles", 3)
    config.resizable = true
    config.vsync = true
    runWithConfig(Marbles(), config)
}

test "the marble collects a coin" {
    let table = Table()
    table.coin = Vec2(200, 90)
    for i in 0..120 { table.step(0.5, 0, 1 / 60.0) }
    assert(table.score == 1, "one coin")
}

test "walls stop the marble" {
    let table = Table()
    for i in 0..600 { table.step(1, 1, 1 / 60.0) }
    assert(table.place.x <= 311 && table.place.y <= 171, "still on the table")
}

test "a round ends" {
    let table = Table()
    for i in 0..ROUND * 60 + 2 { table.step(0, 0, 1 / 60.0) }
    assert(table.over(), "no time left")
}
```

```sh
cd marbles
rook test
rook run
```

The arrow keys stand in for tilting, so you can work on the game without a phone.

## 2. Make it fit every phone

Phones have many shapes, and four lines in this game deal with that.

- `gfx.scaleMode("expand")` fills the whole screen. The canvas gets wider or taller than 320 by 180, so the game reads `canvasWidth()` and `canvasHeight()`, and `resize` tells it when they change.
- `display.safeArea()` is the part without the notch and round corners. Scores and buttons belong there. The table itself may use the whole screen.
- `input.trapBack(true)` turns the Back button into a key. Here the first press pauses and the second one leaves.
- `pause()` runs when a call comes in or the player opens another app. The game waits for a tap when they return, and that tap also decides which way of holding the phone counts as level.

More about each one: [window](/guide/window), [Back button](/guide/device#the-back-button) and [game loop](/guide/game-loop#when-each-method-runs).

## 3. Test tilting without tilting

A [replay](/guide/testing#replays) can hold the phone for you. Save this as `tilt.input`.

```text
0 tilt=0,1,0
2 mouse1
4 tilt=0.4,1.2,0
90 tilt=-0.4,0.9,0
180 tilt=0,1,0
```

```sh
rook run . --headless --frames 200 --input tilt.input --screenshot tilt.png
```

The result is the same on every run, so the picture shows at once when a change breaks the controls.

## 4. Play it on your phone

[Set up Android](/guide/android#set-up-once) once, turn on USB debugging and connect the phone.

```sh
rook run . --target android --watch
```

Leave it running. Change a color or the number `700` in `step`, save, and feel the difference in your hand a moment later, without losing your score. This is the fastest way to tune controls.

Then run the tests on the phone itself.

```sh
rook test . --target android
```

## 5. Give it a name and an icon

Draw a square PNG with 512 pixels, save it as `icon.png` next to `rook.json`, and fill in the settings.

```json
{
  "name": "marbles",
  "version": "1.0.0",
  "entry": "src/main.rook",
  "platforms": {
    "android": {
      "id": "com.example.marbles",
      "label": "Marbles",
      "versionCode": 1,
      "icon": "icon.png",
      "iconBackground": "#1d2b3a",
      "orientation": "landscape",
      "permissions": ["VIBRATE"]
    }
  }
}
```

Choose `id` with care, because it can never change after the first upload. Every setting is listed in the [`rook.json` reference](/guide/manifest#android).

## 6. Build the release

[Create your key](/guide/android-release#create-your-key) once, set its environment variables, and build.

```sh
rook build . --target android --release -o marbles.aab
```

Upload `marbles.aab` in the Play Console. For testers without the store, `rook build . --target android --release` makes an APK that installs directly.

## 7. Put it on the web too

```sh
rook build . --target web
```

The same project becomes a page for itch.io or your own site. Players use the arrow keys, or tilt where the browser allows it. [Web builds](/guide/web) explains the upload.

## Where to go next

- Add ads or purchases with a [Java bridge](/guide/android-java).
- Translate it with [several languages](/guide/localization).
- Go through the [release checklist](/guide/checklist) before you publish.
