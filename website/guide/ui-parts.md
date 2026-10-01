# Windows, forms and game controls

Three modules hold the larger parts of an interface. They are separate, so a game only gets what it imports.

| Module | Holds |
| --- | --- |
| `game.ui.windows` | `Window`, `Desk`, `WindowList`, `MessageBox`, `MenuBar`, `TabView`, `Accordion`, `SideBar` |
| `game.ui.forms` | `Form`, `Card`, `Frame`, `Heading`, `Link`, `Range`, `Stepper`, `ToggleGroup`, `TagList`, `Calendar`, `DateField`, `PropertyGrid`, `ColorField` |
| `game.ui.play` | `Meter`, `Cooldown`, `RadialMenu`, `KeyBinder`, `Hint`, `Speech` |

Everything works with a mouse, fingers, a keyboard and a gamepad. Most of it is also an element in [interface files](/guide/ui-files#elements).

## Windows

A `Desk` holds the windows. The player can move them, change their size, and minimize, maximize or close them:

```rook
import game
import game.ui as ui
import game.ui.windows as windows

class Tools extends App {
    var root: ui.Root = ui.Root()
    var desk: windows.Desk = windows.Desk()

    override fn init() {
        let body = ui.Column(0, 0, 6)
        body.add(ui.Label("Drag the title to move me", 0, 0))
        body.add(ui.CheckBox("Show grid", 0, 0))
        let window = windows.Window("Tools", body, 180, 120)
        window.mayClose = fn() -> Bool { print("closing"); return true }
        this.desk.open(window, 20, 20)
        this.root.add(this.desk)
        this.root.add(windows.WindowList(this.desk))
        windows.message(this.root, "Save?", "The level has changes.", ["Save", "Discard"], fn(answer: Int) {
            print("answer ${answer}")
        }, "question")
    }

    override fn update(dt: Float) {
        this.root.fill()
        this.root.update()
    }
    override fn draw() { clear(0x121827); this.root.draw() }
}

fn main() { run(Tools(), 480, 270, "Tools", 2) }
```

`window.modal` keeps the player in one window. `mayClose` can return `false` to keep it open. `foldable` adds a button that leaves only the title, and `icon` takes a region of a picture.

A `TabView` has pages. The player can close those that are added with `true` at the end, as in `view.page("Notes", body, true)`. It has `mayClose` and `closed` too.

## Forms

A form shows a message below each field that is not right, and only submits when all are:

```rook
import game
import game.ui as ui
import game.ui.forms as forms

fn main() {
    window(320, 240, "Join", 2)
    let root = ui.Root()
    let form = forms.Form()
    let name = form.input("Name", [forms.required(), forms.letters(3, 12)])
    form.input("Email", [forms.email()])
    let send = ui.Button("Send", 0, 0, 80, 22)
    send.clicked.connect(fn(unused: Int) { form.submit() })
    form.add(send)
    form.submitted.connect(fn(unused: Int) { print("Welcome, ${name.value}") })
    root.add(form)
    while running() {
        root.fill()
        root.update()
        clear(0x121827)
        root.draw()
        present()
    }
}
```

`forms.between(1, 10)` checks a number and `forms.matches("[a-z]+", "Small letters only")` a pattern. A check of your own is a function that returns the message, or an empty text.

`PropertyGrid` lists values with their names for tools and editors. It reads them in every step, so they can also change elsewhere.

## Game controls

```rook
import game
import game.input as input
import game.ui as ui
import game.ui.play as play

fn main() {
    window(320, 180, "Battle", 2)
    let actions = input.InputMap()
    actions.bind("jump", "space")
    actions.bindGamepad("jump", 0, "a")
    let root = ui.Root()
    let health = play.Meter(8, 8, 120, 12)
    health.label = "Health"
    health.value = 1
    root.add(health)
    let fire = play.Cooldown("Q", 8, 30, 40)
    fire.seconds = 3
    fire.clicked.connect(fn(unused: Int) { health.value -= 0.2 })
    root.add(fire)
    root.add(play.Hint(actions, "jump", "Jump"))
    root.add(play.KeyBinder(actions, "jump", 8, 100, 120, 22))
    while running() {
        root.update()
        clear(0x121827)
        root.draw()
        present()
    }
}
```

- `Meter` follows its value and leaves a trail of what was lost.
- `Cooldown` is a button for a skill. It counts down after each use, and `uses` limits how often it works.
- `Hint` shows the key or the button for an action, and changes when the player picks up a gamepad.
- `KeyBinder` lets the player choose another key or button for an action.
- `RadialMenu` opens a ring of choices around a place. Point at one with the mouse or a stick.
- `Speech` writes a text letter by letter with a portrait and answers.
