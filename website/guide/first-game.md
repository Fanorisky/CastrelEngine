# Your first game

In this tutorial you build Star Catcher. Stars fall from the sky, and you catch them in a basket. Miss three and the game is over. It uses no image or sound files.

<LiveSample id="catcher" />

Start with a new project and keep it running while you edit.

```sh
rook new catcher --game
rook run catcher --watch
```

Replace `catcher/src/main.rook` with the code of each step. If an edit cannot be applied to the running game, the terminal says so. Close the window and start it again.

## Step 1: move the basket

```rook
import game

class Catcher extends App {
    var basket: Box = Box(140, 160, 40, 8)

    override fn update(dt: Float) {
        if down("left") { this.basket.x -= 220 * dt }
        if down("right") { this.basket.x += 220 * dt }
        this.basket.x = clamp(this.basket.x, 0, 280)
    }

    override fn draw() {
        clear(0x1b1640)
        rect(this.basket.x, this.basket.y, this.basket.w, this.basket.h, 0xff9a6b)
    }
}

fn main() { run(Catcher(), 320, 180, "Star Catcher", 3) }
```

`Box` holds a position and a size. The canvas is 320 pixels wide and the basket 40, so `clamp` keeps `x` between 0 and 280.

## Step 2: drop the stars

A star needs a position and a speed, so it gets its own class. An array holds all the stars that are falling.

```rook
import game

class Star {
    var x: Float
    var y: Float
    var speed: Float
}

class Catcher extends App {
    var basket: Box = Box(140, 160, 40, 8)
    var stars: [Star] = []
    var wait: Float = 0

    override fn update(dt: Float) {
        if down("left") { this.basket.x -= 220 * dt }
        if down("right") { this.basket.x += 220 * dt }
        this.basket.x = clamp(this.basket.x, 0, 280)

        this.wait -= dt
        if this.wait <= 0 {
            this.wait = 0.8
            this.stars.push(Star(10 + random() * 300, -6, 60 + random() * 40))
        }

        let falling: [Star] = []
        for star in this.stars {
            star.y += star.speed * dt
            if star.y < 186 { falling.push(star) }
        }
        this.stars = falling
    }

    override fn draw() {
        clear(0x1b1640)
        for star in this.stars { circle(star.x, star.y, 4, 0xffe2a8) }
        rect(this.basket.x, this.basket.y, this.basket.w, this.basket.h, 0xff9a6b)
    }
}

fn main() { run(Catcher(), 320, 180, "Star Catcher", 3) }
```

`wait` counts down to the next star. The loop moves every star and copies the ones still on screen into a new array. That is safer than removing items from an array while looping over it.

## Step 3: add rules

The finished game counts caught and missed stars, makes a sound, speeds up over time, and restarts after a loss. `catches` is a separate method so that a test can call it.

```rook
import game

class Star {
    var x: Float
    var y: Float
    var speed: Float
}

class Catcher extends App {
    var basket: Box = Box(140, 160, 40, 8)
    var stars: [Star] = []
    var wait: Float = 0
    var score: Int = 0
    var missed: Int = 0

    fn over() -> Bool { return this.missed >= 3 }

    fn restart() {
        this.stars = []
        this.wait = 0
        this.score = 0
        this.missed = 0
    }

    fn catches(star: Star) -> Bool {
        return this.basket.overlaps(Box(star.x - 4, star.y - 4, 8, 8))
    }

    override fn update(dt: Float) {
        if this.over() {
            if pressed("space") || pressed("mouse1") { this.restart() }
            return
        }
        if down("left") { this.basket.x -= 220 * dt }
        if down("right") { this.basket.x += 220 * dt }
        if down("mouse1") { this.basket.x = mouseX() - 20 }
        this.basket.x = clamp(this.basket.x, 0, 280)

        this.wait -= dt
        if this.wait <= 0 {
            this.wait = max(0.3, 0.9 - this.score * 0.02)
            this.stars.push(Star(10 + random() * 300, -6, 60 + random() * 40 + this.score * 2))
        }

        let falling: [Star] = []
        for star in this.stars {
            star.y += star.speed * dt
            if this.catches(star) {
                this.score += 1
                tone(500 + this.score % 8 * 60, 0.06)
            } else if star.y > 186 {
                this.missed += 1
                tone(120, 0.2)
            } else { falling.push(star) }
        }
        this.stars = falling
    }

    override fn draw() {
        clear(0x1b1640)
        for star in this.stars { circle(star.x, star.y, 4, 0xffe2a8) }
        rect(this.basket.x, this.basket.y, this.basket.w, this.basket.h, 0xff9a6b)
        text("${this.score}", 10, 10, 0xffffff, 2)
        for i in 0..3 - this.missed { circle(308 - i * 14, 16, 4, 0xff5d73) }
        if this.over() {
            text("GAME OVER", 106, 70, 0xffffff, 2)
            text("SPACE OR CLICK TO PLAY AGAIN", 76, 96, 0xcfc4f2, 1)
        }
    }
}

fn main() { run(Catcher(), 320, 180, "Star Catcher", 3) }

test "the basket catches a star that touches it" {
    let app = Catcher()
    assert(app.catches(Star(160, 158, 60)), "above the basket")
    assert(!app.catches(Star(20, 158, 60)), "far to the left")
}

test "three misses end the game" {
    let app = Catcher()
    app.missed = 3
    assert(app.over(), "over")
    app.restart()
    assert(!app.over() && app.score == 0, "a new round")
}
```

Holding the mouse button also moves the basket, so the game works on a phone without extra code.

## Step 4: test and share

```sh
rook test catcher
rook bundle catcher -o dist/catcher
```

The bundle is a native program for your computer. [Desktop](/guide/desktop), [web](/guide/web) and [Android](/guide/android) explain how to publish it.

## Ideas to try

- Keep the best score with [save data](/guide/save-data).
- Burst some [particles](/guide/particles) when a star is caught.
- Add a title screen with [scenes](/guide/scenes).
