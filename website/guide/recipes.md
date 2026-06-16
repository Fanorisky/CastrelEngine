# Recipes

Short answers to things that almost every game needs. Each program runs as it is. Copy the part you want.

## Jump that feels good

Players press jump a little too early or a little too late. Remember the press for a moment, and allow a jump shortly after leaving an edge.

```rook
import game

class Jumper extends App {
    var body: Box = Box(40, 100, 12, 16)
    var speed: Float = 0
    var ground: Float = 0
    var wish: Float = 0

    override fn update(dt: Float) {
        this.ground -= dt
        this.wish -= dt
        if pressed("space") { this.wish = 0.12 }
        if down("left") { this.body.x -= 90 * dt }
        if down("right") { this.body.x += 90 * dt }

        if this.wish > 0 && this.ground > 0 {
            this.speed = -230
            this.wish = 0
            this.ground = 0
        }
        // Letting go early makes a smaller jump.
        if this.speed < -90 && !down("space") { this.speed = -90 }
        this.speed = min(this.speed + 620 * dt, 300.0)
        this.body.y += this.speed * dt
        if this.body.y > 134 && this.body.x < 200 {
            this.body.y = 134
            this.speed = 0
            this.ground = 0.08
        }
        if this.body.y > 200 { this.body = Box(40, 100, 12, 16); this.speed = 0 }
    }

    override fn draw() {
        clear(0x171633)
        rect(0, 150, 212, 30, 0x4c5a96)
        rect(this.body.x, this.body.y, this.body.w, this.body.h, 0xffc766)
    }
}

fn main() { run(Jumper(), 320, 180, "Jump", 3) }
```

## Stop for a moment on a hit

A pause of a few hundredths of a second and a small shake make a hit feel heavy.

```rook
import game
import game.camera as camera

class Hit extends App {
    var view: camera.Camera2D = camera.Camera2D(320, 180)
    var stop: Float = 0
    var x: Float = 0

    override fn init() { this.view.center = Vec2(160, 90) }

    override fn update(dt: Float) {
        this.view.update(dt)
        if pressed("space") {
            this.stop = 0.06
            this.view.shake(5, 0.2)
        }
        if this.stop > 0 { this.stop -= dt; return }
        this.x += 120 * dt
        if this.x > 320 { this.x -= 320 }
    }

    override fn draw() {
        clear(0x171633)
        this.view.begin()
        circle(this.x, 90, 10, 0xff5d73)
        this.view.end()
        text("SPACE TO HIT", 8, 8, 0xffffff, 1)
    }
}

fn main() { run(Hit(), 320, 180, "Hit", 3) }
```

The camera updates before the check, so it shakes while the game stands still.

## Slow motion

Change `dt` for the world and leave the interface alone.

```rook
import game

class Slow extends App {
    var angle: Float = 0
    var time: Float = 1

    override fn update(dt: Float) {
        var goal = 1.0
        if down("space") { goal = 0.15 }
        this.time += (goal - this.time) * min(dt * 8, 1.0)
        let world = dt * this.time
        this.angle += world * 4
    }

    override fn draw() {
        clear(0x171633)
        circle(160 + cos(this.angle) * 60, 90 + sin(this.angle) * 60, 8, 0xffc766)
        text("HOLD SPACE", 8, 8, 0xffffff, 1)
    }
}

fn main() { run(Slow(), 320, 180, "Slow motion", 3) }
```

## A number that counts up

Show a value that follows the real one. Points and money feel better this way.

```rook
import game

class Score extends App {
    var points: Int = 0
    var shown: Float = 0

    override fn update(dt: Float) {
        if pressed("space") { this.points += 250 }
        let gap = this.points - this.shown
        this.shown += min(max(gap * 6 * dt, 40 * dt), gap)
    }

    override fn draw() {
        clear(0x171633)
        text("${int(this.shown)}", 20, 80, 0xffd34d, 2)
    }
}

fn main() { run(Score(), 320, 180, "Score", 3) }
```

## Waves of enemies

A [coroutine](/guide/timers) reads like a plan of the level.

```rook
import game
import game.tasks as tasks

class Enemy { var x: Float; var y: Float = -10 }

class Waves extends App {
    var jobs: tasks.Scheduler = tasks.Scheduler()
    var enemies: [Enemy] = []

    override fn init() { this.jobs.start(this.plan()) }

    coroutine fn plan() {
        for wave in 1..4 {
            for i in 0..wave * 3 {
                this.enemies.push(Enemy(20 + random() * 280))
                for step in 0..15 { yield }
            }
            while this.enemies.length > 0 { yield }
        }
        print("all waves done")
    }

    override fn update(dt: Float) {
        this.jobs.update()
        var i = 0
        while i < this.enemies.length {
            this.enemies[i].y += 80 * dt
            if this.enemies[i].y > 190 { this.enemies.remove(i) } else { i += 1 }
        }
    }

    override fn draw() {
        clear(0x171633)
        for enemy in this.enemies { circle(enemy.x, enemy.y, 6, 0xff5d73) }
    }
}

fn main() { run(Waves(), 320, 180, "Waves", 3) }
```

## Random, but fair

Pure chance gives the same thing four times in a row. Draw from a bag instead, and fill it again when it is empty.

```rook
import game.math as math

class Bag {
    var items: [String]
    var random: math.RandomStream
    private var left: [String] = []

    fn next() -> String {
        if this.left.length == 0 { for item in this.items { this.left.push(item) } }
        let i = this.random.nextInt(this.left.length)
        let item = this.left[i]
        this.left.remove(i)
        return item
    }
}

test "every item comes once per round" {
    let bag = Bag(["sword", "bow", "axe"], math.RandomStream(5))
    let seen: [String] = []
    for i in 0..3 {
        let item = bag.next()
        for other in seen { assert(other != item, "twice") }
        seen.push(item)
    }
}
```

## Chances with weights

```rook
import game.math as math

struct Loot { var name: String; var weight: Int }

fn pick(table: [Loot], random: math.RandomStream) -> String {
    var total = 0
    for loot in table { total += loot.weight }
    var ticket = random.nextInt(total)
    for loot in table {
        if ticket < loot.weight { return loot.name }
        ticket -= loot.weight
    }
    return ""
}

test "common things are common" {
    let random = math.RandomStream(3)
    let table = [Loot("coin", 90), Loot("gem", 10)]
    var gems = 0
    for i in 0..1000 { if pick(table, random) == "gem" { gems += 1 } }
    assert(gems > 60 && gems < 140, "about one in ten")
}
```

## Aim at something

```rook
import game
import game.math as math

class Turret extends App {
    var angle: Float = 0

    override fn update(dt: Float) {
        let goal = atan2(mouseY() - 90.0, mouseX() - 160.0)
        this.angle = math.rotateTowards(this.angle, goal, 3 * dt)
    }

    override fn draw() {
        clear(0x171633)
        circle(160, 90, 12, 0x8d6bff)
        line(160, 90, 160 + cos(this.angle) * 30, 90 + sin(this.angle) * 30, 0xffffff)
    }
}

fn main() { run(Turret(), 320, 180, "Turret", 3) }
```

`rotateTowards` always takes the short way around.

## Many bullets

Reuse objects from a [pool](/guide/state), or keep simple bullets in a [sprite batch](/guide/sprites#thousands-of-sprites). For a few hundred, a plain array is fine. Remove a dead one by moving the last one into its place, which is fast in long lists.

```rook
import game

class Bullet { var x: Float; var y: Float; var angle: Float }

class Storm extends App {
    var bullets: [Bullet] = []
    var turn: Float = 0

    override fn update(dt: Float) {
        this.turn += 7 * dt
        for i in 0..4 { this.bullets.push(Bullet(160, 90, this.turn + i * 1.5708)) }
        var i = 0
        while i < this.bullets.length {
            let b = this.bullets[i]
            b.x += cos(b.angle) * 90 * dt
            b.y += sin(b.angle) * 90 * dt
            if b.x > 0 && b.x < 320 && b.y > 0 && b.y < 180 { i += 1; continue }
            this.bullets[i] = this.bullets[this.bullets.length - 1]
            this.bullets.pop()
        }
    }

    override fn draw() {
        clear(0x171633)
        for b in this.bullets { rect(b.x, b.y, 2, 2, 0xffc766) }
        text("${this.bullets.length}", 8, 8, 0xffffff, 1)
    }
}

fn main() { run(Storm(), 320, 180, "Storm", 3) }
```

## A photo button

```rook
import game
import game.display as display
import game.save as save

class Photo extends App {
    var count: Int = 0

    override fn update(dt: Float) {
        if pressed("f12") {
            this.count += 1
            let path = save.directory("photo") + "photo${this.count}.png"
            if display.screenshot(path) { print("saved ${path}") }
        }
    }

    override fn draw() {
        clear(0x304060)
        circle(160, 90, 40, 0xffc766)
    }
}

fn main() { run(Photo(), 320, 180, "Photo", 3) }
```

## Switch to fullscreen

```rook
import game
import game.display as display

class Screen extends App {
    override fn update(dt: Float) {
        if pressed("f11") { display.toggleFullscreen() }
    }
    override fn draw() {
        clear(0x171633)
        text("F11", 20, 80, 0xffffff, 2)
    }
}

fn main() { run(Screen(), 320, 180, "Fullscreen", 3) }
```

## Something new every day

Use the date as the seed, and every player gets the same level today.

```rook
import game.math as math
import time

fn dailySeed(date: time.DateTime) -> Int { return date.year * 10000 + date.month * 100 + date.day }

fn main() {
    let random = math.RandomStream(dailySeed(time.now()))
    print("today's level has ${5 + random.nextInt(10)} rooms")
}

test "a new day is a new seed" {
    let first = time.fromUnixMillis(0)
    let second = time.fromUnixMillis(time.DAY)
    assert(dailySeed(first) == 19700101, "the first day")
    assert(dailySeed(first) != dailySeed(second), "another day")
}
```

`time.now()` is in UTC, so the level changes at the same moment everywhere.
