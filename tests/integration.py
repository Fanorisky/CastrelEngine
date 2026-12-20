"""Compare Castrel programs across source, bytecode and native builds."""
import io
import json
import math
import os
import re
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import time

from PIL import Image
from PIL.PngImagePlugin import PngInfo

suite, rook, vm = sys.argv[1:]
repo = Path(__file__).resolve().parents[1]
game_dir = repo / "examples/platformer"


def run(*args, code=0, stdin=None):
    p = subprocess.run(list(map(str, args)), capture_output=True, input=stdin,
                       text=True, timeout=120)
    if p.returncode != code:
        raise AssertionError(f"{args} returned {p.returncode}, expected {code}\n{p.stdout}\n{p.stderr}")
    return p


def source(text):
    path = Path("test.rook")
    path.write_text(text, encoding="utf-8")
    return path


def template():
    run(rook, "new", "sample", "--game")
    assert "1 passed, 0 failed" in run(rook, "test", "sample").stdout
    run(rook, "run", "sample", "--frames", "4", "--screenshot", "window.png")
    run(rook, "run", "sample", "--headless", "--screenshot", "offline.png")
    assert Path("window.png").read_bytes() == Path("offline.png").read_bytes()
    assert "Castrel Engine" in Path("sample/src/main.rook").read_text()
    assert "3 passed, 0 failed" in run(rook, "test", repo / "examples/runner").stdout
    path = source("""
test "first" { window(8, 8, "first", 1); present(); assert(frame() == 1, "tick") }
test "second" { window(8, 8, "second", 1); assert(frame() == 0, "fresh VM") }
""")
    assert "2 passed, 0 failed" in run(rook, "test", path).stdout


def in_parallel(jobs):
    with ThreadPoolExecutor(min(len(jobs), os.cpu_count())) as pool:
        for job in [pool.submit(*job) for job in jobs]:
            job.result()


def page_package():
    shutil.copytree(repo / "examples/panels", "panels")
    os.chdir("panels")

    def passes(name, count):
        assert f"{count} passed, 0 failed" in run(rook, "test", f"tests/{name}.rook").stdout, name

    counts = {"panels": 3, "typed": 4, "rules": 5, "live": 4, "bind": 3, "parts": 5}
    in_parallel([(passes, name, count) for name, count in counts.items()])
    done = subprocess.run([rook, "test", "tests/design.rook"], cwd=repo / "examples/panels", capture_output=True, text=True)
    assert "10 passed, 0 failed" in done.stdout, done.stderr
    page = Path("assets/settings.ui")
    page.write_text(page.read_text().replace('id="music" value', 'id="music" valeu'))
    message = run(rook, "test", "tests/typed.rook", code=1).stderr
    assert "settings.ui:6:28: error: <slider> has no valeu" in message, message


def input_api():
    path = source('''
import game.input as input
fn main() {
    window(8, 8, "input", 1)
    let actions = input.InputMap()
    actions.bind("jump", "space")
    actions.bindGamepad("jump", 0, "a")
    actions.bindAxis("move", "left", "right")
    actions.bindGamepadAxis("move", 0, "leftx", 1)
    assert(actions.bindingsCount() == 4, "binding count")
    assert(actions.wasPressed("jump") && actions.isDown("jump"), "pressed action")
    assert(actions.axis("move") == 1, "keyboard axis")
    assert(mouseWheelX() == 1 && mouseWheelY() == 1, "wheel")
    present()
    assert(released("space") && !actions.isDown("jump"), "released action")
    assert(actions.axis("move") == 0 && mouseWheelY() == 0, "axis released")
    present()
    assert(actions.wasPressed("jump") && actions.isDown("jump"), "replay gamepad")
    assert(gamepadCount() == 1 && gamepadDown(0, "a"), "gamepad count")
    assert(mouseX() == 6 && mouseY() == 3 && input.mouseDeltaX() == 6, "mouse")
    assert(input.typedText() == "Ab é", "text")
    actions.stickDeadzone = 0.25
    assert(abs(actions.axis("move") - 0.5) < 0.00001, "rescaled analog input")
    actions.rebind("jump", "gamepad.a")
    present()
    assert(!actions.pressed("jump") && actions.down("jump"), "no repeated edges")
    assert(input.mouseDeltaX() == 0 && input.typedText() == "", "single tick input")
    assert(mouseY() == 3 && actions.axis("move") == 0.5, "held state")
    present()
    assert(!actions.down("jump") && actions.released("jump"), "button release")
    assert(input.mouseDeltaY() == -2 && actions.axis("move") == 0, "deadzone")
    input.cursor(false, true)
    input.cursor(true, false)
    present()
    assert(gamepadCount() == 0 && !actions.released("jump"), "disconnect")
    actions.clearAction("jump")
    assert(actions.bindingsCount() == 2 && !actions.isDown("jump"), "clear action")
    actions.clear()
    assert(actions.bindingsCount() == 0, "clear bindings")
    print("ok")
}
''')
    Path("controls.input").write_text("0 space right wheelup wheelright\n1\n"
                                     "2 pad0_a pad0_leftx=0.625 mouse=6,3 text=Ab%20é\n"
                                     "4 pad0_leftx=-0.2 mouse=6,1\n5\n")
    flags = ["--headless", "--frames", "6", "--input", "controls.input"]
    run(rook, "build", path, "-o", "input.rbc")
    run(rook, "build", path, "--native", "-o", "input-app")
    for cmd in ((rook, "run", path), (vm, "input.rbc"), ("./input-app",)):
        assert run(*cmd, *flags).stdout == "ok\n"
    assert run("./input-app", *flags, "--limit", 500000).stdout == "ok\n"
    touch = repo / "tests/cases/touch.rook"
    run(rook, "build", touch, "-o", "touch.rbc")
    run(rook, "build", touch, "--native", "-o", "touch-app")
    for name in ("scroll_drag", "hover", "keyboard", "correction", "code", "code_touch", "code_tools", "code_keys", "controls", "lists"):
        case = repo / "tests/cases" / name
        assert run(rook, "run", case.with_suffix(".rook"), "--headless",
                   "--input", case.with_suffix(".input")).stdout == "ok\n"
    assert run(rook, "run", repo / "tests/cases/document.rook", "--headless").stdout == "ok\n"
    case = repo / "tests/cases/parts"
    run(rook, "build", case.with_suffix(".rook"), "--native", "-o", "parts-app")
    for cmd in ((rook, "run", case.with_suffix(".rook")), ("./parts-app",)):
        assert run(*cmd, "--headless", "--assets", repo / "examples/shared",
                   "--input", case.with_suffix(".input")).stdout == "ok\n"
    case = repo / "tests/cases/leaving"
    left = run(rook, "run", case.with_suffix(".rook"), "--headless", "--frames", 200, "--assets", repo / "tests/cases",
               "--input", case.with_suffix(".input")).stdout.splitlines()
    assert left == ["escape 0 true", "escape 1 false", "resumed", "escape 1 false", "left 1"], left
    Path("names.rook").write_text("""import game
import game.input as input
fn main() {
    let actions = input.InputMap()
    for i in 0..2 { actions.bind("jump", "spcae") }
    actions.bindAxis("move", "key.a", "Left Shift")
    actions.bind("jump", "gamepad.a")
    window(8, 8, "Names", 1)
    for i in 0..2 { if actions.down("jump") || actions.axis("move") != 0 { print("no") } }
}
""")
    said = run(rook, "run", "names.rook", "--headless").stderr
    assert said.count("no key is named") == 1 and '"spcae"' in said, said

    flags = ["--headless", "--input", repo / "tests/cases/touch.input"]
    for cmd in ((rook, "run", touch), (vm, "touch.rbc"), ("./touch-app",)):
        assert run(*cmd, *flags).stdout == "ok\n"
    motion = Path("motion.rook")
    motion.write_text("""import game
import game.motion as motion
fn main() {
    window(40, 40, "motion", 1)
    assert(!motion.available() && motion.pull().y == 1, "no sensor")
    present()
    let tilted = motion.pull()
    assert(motion.available() && tilted.x == 0.5 && tilted.y == -1 && tilted.z == 2.25, "tilt")
    present()
    assert(motion.pull().x == 0.5, "keeps the last value")
}
""")
    Path("motion.input").write_text("1 tilt=0.5,-1,2.25\n2\n")
    run(rook, "run", motion, "--headless", "--input", "motion.input")
    for bad in ("tilt=1,2", "tilt=1,2,3,4", "tilt=1,2,x"):
        Path("bad-tilt.input").write_text(f"0 {bad}\n")
        error = run(rook, "run", motion, "--headless", "--input", "bad-tilt.input", code=1).stderr
        assert "replay" in error, error
    device = Path("device.rook")
    device.write_text("""import game
import game.input as input
import game.quality as quality
import game.system as system
fn main() {
    window(40, 40, "device", 1)
    assert(system.languages().length == 1 && system.languages()[0] == "en", "language")
    assert(!system.mobile() && !system.openUrl("https://example.com/a?b=c"), "simulated player")
    assert(!input.rumble(0, 1, 1, 0.2) && !input.rumble(-1, 0, 0, 0), "no gamepad")
    print(system.platform())
    for expected in ["keyboard", "touch", "touch", "gamepad", "mouse", "keyboard", "gamepad"] {
        assert(input.lastDevice() == expected, "expected ${expected}, not ${input.lastDevice()}")
        present()
    }
    let sharp = quality.Adaptive(0.3, 1)
    assert(abs(sharp.value() - 0.5) < 0.001, "starts low")
    for i in 0..2000 { sharp.update() }
    assert(sharp.value() == 1 && sharp.lateness() == 0, "fast frames raise it")
    sharp.fps = 1000000000
    for i in 0..2000 { sharp.update(); present() }
    assert(sharp.value() == sharp.low && sharp.lateness() == 1, "late frames lower it")
}
""")
    Path("device.input").write_text(
        "1 touch0=5,5\n2 back\n3 pad0_a\n4 mouse1\n5 a\n6 pad0_leftx=0.9\n")
    printed = run(rook, "run", device, "--headless", "--input", "device.input").stdout
    assert printed.strip() == {"win32": "windows", "cygwin": "windows"}.get(sys.platform, "linux")
    for url in ("file:///etc/passwd", "javascript:1", "https://a b", 'https://a"b'):
        Path("url.rook").write_text(f"""import game.system as system
fn main() {{ system.openUrl({json.dumps(url)}) }}
""")
        assert "openUrl" in run(rook, "run", "url.rook", "--headless", code=1).stderr, url
    bridge = Path("bridge.rook")
    bridge.write_text("""import game
import game.android as android
fn main() {
    window(40, 40, "bridge", 1)
    assert(android.available("ads") && !android.available("shop"), "bridges of the replay")
    assert(android.call("ads", "show", "") && !android.call("shop", "buy", ""), "call")
    assert(android.messages("ads").length == 0, "nothing yet")
    present()
    present()
    let received = android.messages("ads")
    assert(received.length == 2 && received[0] == "reward: 5" && received[1] == "clo:sed", "messages")
    assert(android.messages("ads").length == 0 && android.messages("shop").length == 0, "read once")
}
""")
    Path("bridge.input").write_text("1 message=ads:reward:%205\n2 message=ads:clo:sed\n")
    run(rook, "run", bridge, "--headless", "--input", "bridge.input")
    for bad in ("message=ads", "message=:x", "message=ads:%2"):
        Path("bad-message.input").write_text(f"0 {bad}\n")
        error = run(rook, "run", bridge, "--headless", "--input", "bad-message.input", code=1).stderr
        assert "replay" in error, error
    Path("bad-touch.input").write_text("0 touch10=1,1\n")
    assert "invalid replay" in run(rook, "run", touch, "--headless", "--input", "bad-touch.input",
                                   code=1).stderr
    # A live window accepts text without a UI, and an explicit stop is honoured.
    path = source('''import game.input as input
fn main() {
    window(16, 16, "live text", 1)
    assert(input.textInputActive(), "active at open")
    input.stopTextInput()
    assert(!input.textInputActive(), "stopped")
    input.startTextInput()
    input.textInputArea(2, 2, 10, 10, 4)
    present()
    assert(input.textInputActive(), "started")
    print("ok")
}''')
    assert run(rook, "run", path, "--frames", 2).stdout == "ok\n"
    flags = ["--headless", "--frames", "6", "--input", "controls.input"]
    lifecycle = (repo / "tests/cases/lifecycle.rook").read_text()
    path = source(lifecycle.replace("e32x16uvld", "e32x16uvpv80x60vruvuvld"))
    Path("lifecycle.input").write_text("1 focus=lost\n2 resize=80,60\n3 focus=gained\n")
    assert run(rook, "run", path, "--headless", "--frames", 5,
               "--input", "lifecycle.input").stdout == "ok\n"
    Path("controls.input").write_text("0 pad1_leftx=nan\n")
    assert "invalid replay" in run(vm, "input.rbc", *flags, code=1).stderr
    path = source('extern fn castrelCursor(s: String)\nfn main() { window(8,8,"",1); castrelCursor("bad") }')
    assert "invalid arguments" in run(rook, "run", path, "--headless", code=1).stderr
    path = repo / "tests/cases/expand.rook"
    Path("expand.input").write_text("0\n2 resize=2400,1080\n4 resize=1080,2400\n6 resize=640,360\n")
    run(rook, "build", path, "--native", "-o", "expand-app")
    shots = []
    for cmd in ((rook, "run", path), ("./expand-app",)):
        for frames in (2, 3, 8):
            shots.append(f"expand{len(shots)}.png")
            run(*cmd, "--headless", "--frames", frames, "--input", "expand.input",
                "--assets", game_dir / "assets", "--screenshot", shots[-1])
    assert [Path(p).read_bytes()[16:24] for p in shots] == [
        struct.pack(">II", w, h) for w, h in ((640, 360), (800, 360), (640, 360))] * 2
    assert Path(shots[0]).read_bytes() == Path(shots[3]).read_bytes()
    assert Path(shots[0]).read_bytes() == Path(shots[2]).read_bytes()
    for mode in ("fit", "integer", "stretch", "expand", "window", "zoom"):
        path = source('import game.graphics as graphics\n'
                      f'fn main() {{ window(8,8,"",1); graphics.scaleMode("{mode}"); present() }}')
        result = run(rook, "run", path, "--headless", code=int(mode == "zoom"))
        assert mode != "zoom" or "expected scale mode" in result.stderr


def display():
    path = repo / "tests/cases/display.rook"
    run(rook, "build", path, "--native", "-o", "display-app")
    run(rook, "build", path, "-o", "display.rbc")
    shot = Path("shot é.png")
    for cmd in ((rook, "run", path), (vm, "display.rbc"), ("./display-app",)):
        for flags in ((), ("--headless",)):
            result = run(*cmd, *flags, "--screenshot", "exit.png")
            assert result.stdout == ("headless\n" if flags else "window\n")
            assert shot.read_bytes() == Path("exit.png").read_bytes()
            with Image.open(shot) as image:
                assert image.size == (64, 48)
                assert image.convert("RGB").getpixel((2, 2)) == (0x10, 0x20, 0x30)
            shot.unlink()
    path = source('import game.display as display\n'
                  'fn main() { window(8,8,"",1); display.setWindowSize(0, 8) }')
    assert "expected dimension" in run(rook, "run", path, code=1).stderr


def audio():
    path = repo / "tests/cases/audio.rook"
    shutil.copy(game_dir / "assets/chime.wav", "chime.wav")
    run("oggenc", "--quiet", "chime.wav", "-o", "tune.ogg")
    run(rook, "build", path, "-o", "audio.rbc")
    run(rook, "build", "audio.rbc", "--native", "-o", "player")
    for cmd in ((rook, "run", path), (vm, "audio.rbc"), ("./player", "--limit", "1000000"),
                ("./player",)):
        assert run(*cmd, "--headless", "--assets", ".").stdout == "ok\n"
    live = source('''import game.audio as audio
fn main() {
    window(16, 16, "stream", 1)
    let v = audio.stream("tune.ogg").play()
    for i in 0..5 { present() }
    assert(v.active(), "live stream")
    v.stop()
}''')
    run(rook, "run", live, "--assets", ".")


def asset_watch():
    path = source('''import fs
import game.graphics as gfx
fn main() {
    window(8, 8, "watch", 1)
    let tile = texture("tile.png")
    fs.writeText("ready", "")
    while running() && gfx.imageWidth(tile) == 1 { present() }
}''')
    Path("assets").mkdir()
    tile = Path("assets/tile.png")

    def start(value):
        Image.new("RGBA", (1, 1)).save(tile)
        Path("ready").unlink(missing_ok=True)
        game = subprocess.Popen([rook, "run", str(path), "--headless", "--frames", "1000000000"],
                                stderr=subprocess.PIPE, text=True,
                                env={**os.environ, "ROOK_WATCH": value})
        limit = time.monotonic() + 60
        while not Path("ready").exists():
            assert game.poll() is None and time.monotonic() < limit, "game did not start"
            time.sleep(0.02)
        return game

    Image.new("RGBA", (2, 1)).save("next.png")
    update = Path("next.png").read_bytes()
    game = start("1")
    try:
        tile.write_bytes(update[:40])
        time.sleep(1)
        tile.write_bytes(update)
        errors = game.communicate(timeout=60)[1].splitlines()
    finally:
        game.kill()
    assert game.returncode == 0 and len(errors) == 2, errors
    assert errors[0].startswith("[castrel] keeping asset tile.png: "), errors
    assert errors[1] == "[castrel] reloaded tile.png", errors

    game = start("0")
    tile.write_bytes(update)
    time.sleep(1)
    assert game.poll() is None, "assets reload only while watching"
    game.kill()
    assert game.communicate()[1] == ""


def tables():
    Path("game/assets").mkdir(parents=True)
    Path("game/src").mkdir()
    Path("game/rook.json").write_text('{"name": "game", "entry": "src/main.rook", "dependencies": {}}')
    data = Path("game/assets/items.json")
    code = Path("game/src/main.rook")
    declarations = """import core
import fs
import game
import game.tables as tables
enum Effect { Plain, Poison(time: Float, power: Int) }
struct Item {
    var id: String
    var price: Int = 10
    var effect: Effect = Effect.Plain
    var upgrade: core.Option<tables.Ref<Item>>
}
struct Monster { var id: String }
"""
    app = """class Demo extends App {
    var items: tables.Table<Item> = tables.load<Item>("items.json")
%s
}
fn main() { run(Demo(), 8, 8, "tables", 1) }
"""

    def write(rows):
        # Editors replace a file in one step.
        Path("next.json").write_text(rows)
        os.replace("next.json", data)

    code.write_text(declarations + app % """    override fn init() {
        let items = this.items
        assert(items.size() == 3 && items.has("bow") && !items.has("x"), "ids")
        assert(items.ids()[1] == "axe" && items.all()[2].id == "bow", "order")
        var sword = items.get("sword")
        match sword.upgrade {
            Some(ref) => assert(items.at(ref).price == 40, "reference")
            None => assert(false, "no reference")
        }
        assert(match sword.effect { Poison(time, power) => time == 3.0 && power == 2, _ => false }, "effect")
        sword.price = 99
        assert(items.get("sword").price == 12 && items.get("bow").price == 10, "copies")
        assert(match items.find("x") { Some(_) => false, None => true }, "find")
        print("ok")
        items.get("nothing")
    }""")
    rows = """[
  { "id": "sword", "price": 12, "effect": { "Poison": { "time": 3, "power": 2 } }, "upgrade": "axe" },
  { "id": "axe", "price": 40, "_note": "later" },
  { "id": "bow" }
]
"""
    write(rows)
    run(rook, "check", "game")
    played = run(rook, "run", "game", "--headless", code=1)
    assert played.stdout == "ok\n" and 'items.json has no row with the id "nothing"' in played.stderr, played

    for old, new, message in [
        ('"axe" }', '"ax" }', '2:95: error: $[0].upgrade: no Item has the id "ax". Did you mean "axe"?'),
        ('"bow"', '"axe"', '4:11: error: $[2].id: the id "axe" is already at $[1]'),
        ('"bow"', '""', "4:11: error: $[2].id: the id is empty"),
        ('"price": 40', '"prize": 40', "3:27: error: $[1].prize: unknown field"),
        ('"price": 40', '"price": "40"', "3:27: error: $[1].price: expected a JSON number"),
        ('"power": 2', '"powr": 2', "2:55: error: $[0].effect.Poison.power: missing field"),
        ('"bow" }', '"bow" ]', "4:17: error: expected ',' or '}'"),
    ]:
        assert old in rows
        write(rows.replace(old, new))
        for command in (("check",), ("build",), ("bundle", "-o", "never")):
            errors = run(rook, command[0], "game", *command[1:], code=1).stderr
            assert "items.json:" + message in errors, errors
    write(rows)
    code.write_text(declarations + app % """    override fn init() {
        let monsters = tables.load<Monster>("items.json")
        this.items.at(tables.Ref<Monster>("sword"))
    }""")
    assert "Ref<" in run(rook, "check", "game", code=1).stderr

    # A running game takes over valid files only.
    code.write_text(declarations + app % """    var seen: Int = 0
    override fn update(dt: Float) {
        let price = this.items.get("sword").price
        if price == this.seen { return }
        this.seen = price
        fs.writeText("price", str(price))
        if price == 14 { quit() }
    }""")

    def shown(price):
        limit = time.monotonic() + 60
        while not Path("price").exists() or Path("price").read_text() != price:
            assert game.poll() is None and time.monotonic() < limit, price
            time.sleep(0.02)

    with open("log", "w") as log:
        game = subprocess.Popen([rook, "run", "game", "--headless", "--frames", "1000000000"], stdout=log,
                                stderr=log, env={**os.environ, "ROOK_WATCH": "1"})
        try:
            shown("12")
            write(rows.replace("12", "13"))
            shown("13")
            write(rows.replace("12", '"14"'))
            time.sleep(1)
            assert game.poll() is None and Path("price").read_text() == "13"
            write(rows.replace("12", "14"))
            assert game.wait(60) == 0
        finally:
            game.kill()
    assert Path("log").read_text().splitlines() == [
        "[castrel] reloaded items.json",
        "[castrel] keeping items.json: $[0].price: expected a JSON number",
        "[castrel] reloaded items.json"], Path("log").read_text()


def generated():
    shutil.copytree(repo / "examples/bestiary", "game")
    data = Path("game/assets/bestiary.cdb")
    sheets = json.loads(data.read_text())
    creatures = sheets["sheets"][0]["lines"]
    code = Path("game/src/main.rook")
    code.write_text(code.read_text() + """
class Watching extends Bestiary {
    private var seen: String = ""
    private var steps: Int = 0
    override fn update(dt: Float) {
        super.update(dt)
        this.steps += 1
        let first = this.creature()
        let now = "${first.name} ${first.health} ${creaturesMossling} ${this.size()}"
        if now == this.seen { return }
        this.seen = now
        fs.writeText("seen", now)
        // The steps show that the game was never started again.
        if first.health == 23 { print("done ${this.steps > 100}"); quit() }
    }
}
""".replace("this.size()", "this.pages()"))
    code.write_text(code.read_text().replace("import core\n", "import core\nimport fs\n", 1)
                    .replace("run(Bestiary()", "run(Watching()"))

    def write():
        Path("next.cdb").write_text(json.dumps(sheets, indent="\t"))
        os.replace("next.cdb", data)

    def shown(text):
        limit = time.monotonic() + 60
        while not Path("seen").exists() or Path("seen").read_text() != text:
            assert game.poll() is None and time.monotonic() < limit, (text, Path("log").read_text())
            time.sleep(0.02)

    def logged(text):
        limit = time.monotonic() + 60
        while text not in Path("log").read_text():
            assert game.poll() is None and time.monotonic() < limit, (text, Path("log").read_text())
            time.sleep(0.02)

    with open("log", "w") as log:
        game = subprocess.Popen([rook, "run", "game", "--offline", "--watch", "--headless", "--frames", "1000000000"],
                                stdout=log, stderr=log)
        try:
            shown("Mossling 20 mossling 5")
            creatures[0]["health"] = 21
            write()
            shown("Mossling 21 mossling 5")
            # A new id is a new constant.
            creatures.append({**creatures[0], "id": "newt", "name": "Newt"})
            write()
            shown("Mossling 21 mossling 6")
            creatures[0]["habitat"] = "forst"
            creatures[0]["health"] = 22
            write()
            logged("bestiary.cdb:")
            time.sleep(1)
            assert 'no row of the sheet habitats has the ID "forst"' in Path("log").read_text(), Path("log").read_text()
            creatures[0]["habitat"] = "forest"
            creatures[0]["health"] = 23
            write()
            assert game.wait(60) == 0
        finally:
            game.kill()
    assert "done true" in Path("log").read_text(), Path("log").read_text()


def page_watch():
    Path("game/assets").mkdir(parents=True)
    shutil.copytree(repo / "examples/panels/src", "game/src")
    os.rename("game/src/lib.rook", "game/src/panels.rook")
    Path("game/rook.json").write_text('{"name": "game", "entry": "src/main.rook", "dependencies": {}}')
    Path("game/src/menu.rook").write_text('import panels as panels\n\n@generate panels.page("menu.ui")\n')
    first = '<column>\n  <slider id="music" value="0.7"/>\n</column>\n'
    code = """import fs
import game
import game.ui as ui
import menu as menu
class Menu extends App {
    var page: menu.Page = menu.load()
    var root: ui.Root = ui.Root()
    var steps: Int = 0
    override fn init() {
        print("start")
        this.root.add(this.page)
        menu.musicSlider(this.page).value = 0.25
    }
    override fn update(dt: Float) {
        this.steps += 1
        this.root.place(0, 0, 200, 100)
        this.root.update()
        SHOW
    }
}
fn main() { run(Menu(), 200, 100, "Menu", 1) }
"""

    def put(path, text):
        Path("next").write_text(text)
        os.replace("next", path)

    def until(ready):
        limit = time.monotonic() + 60
        while not ready():
            assert game.poll() is None and time.monotonic() < limit, Path("log").read_text()
            time.sleep(0.02)

    def shown(text):
        until(lambda: Path("seen").exists() and Path("seen").read_text() == text)

    put("game/assets/menu.ui", first)
    put("game/src/main.rook", code.replace("SHOW", 'fs.writeText("seen", "${menu.musicSlider(this.page).value}")'))
    with open("log", "w") as log:
        game = subprocess.Popen([rook, "run", "game", "--offline", "--watch", "--headless", "--frames", "1000000000"],
                                stdout=log, stderr=log)
        try:
            shown("0.25")
            # A new ID works without a restart, and the page keeps its values.
            second = first.replace("</column>", '  <checkbox id="shake" value="true">Shake</checkbox>\n</column>')
            put("game/assets/menu.ui", second)
            put("game/src/main.rook", code.replace("SHOW", 'fs.writeText("seen", '
                '"${menu.musicSlider(this.page).value} ${menu.shakeCheckbox(this.page).checked}")'))
            shown("0.25 true")
            put("game/assets/menu.ui", second.replace("checkbox", "checkbx"))
            until(lambda: "menu.ui:3:3: error: unknown element <checkbx>" in Path("log").read_text())
            put("game/assets/menu.ui", second)
            put("game/src/main.rook", code.replace("SHOW", 'if menu.shakeCheckbox(this.page).checked '
                '{ print("done"); quit() }'))
            assert game.wait(60) == 0
        finally:
            game.kill()
    # The program never started again.
    lines = Path("log").read_text().splitlines()
    assert "done" in lines and lines.count("start") == 1, lines


def page_inspect():
    Path("game/assets").mkdir(parents=True)
    shutil.copytree(repo / "examples/panels/src", "game/src")
    os.rename("game/src/lib.rook", "game/src/panels.rook")
    Path("game/rook.json").write_text('{"name": "game", "entry": "src/main.rook", "dependencies": {}}')
    code = """import fs
import game
import game.ui as ui
import menu as menu
class Menu extends App {
    var page: menu.Page = menu.load()
    var root: ui.Root = ui.Root()
    var steps: Int = 0
    override fn init() {
        this.root.add(this.page)
    }
    override fn update(dt: Float) {
        this.steps += 1
        this.root.place(0, 0, 200, 100)
        this.root.update()
        SHOW
    }
    override fn draw() { this.root.draw() }
}
fn main() { run(Menu(), 200, 100, "Menu", 1) }
"""
    Path("game/assets/menu.ui").write_text('<column class="menu">\n  <button id="play" class="big" width="80" fill="#102030">Play</button>\n</column>')
    Path("game/assets/menu.style").write_text("button { fill: #ff0000; height: 30 }\n.menu > .big:hover { height: 40 }\n.unheard { height: 1 }\n.set { height: 2 }\nslider { height: 3 }\n"
        ".menu { padding: 10; fill: #203040; font: \"inter.ttf\" 13 }\n")
    shutil.copy(repo / "examples/skins/assets/inter.ttf", "game/assets/inter.ttf")
    Path("game/src/menu.rook").write_text('import panels as panels\n\n@generate panels.page("menu.ui", "menu.style")\n')
    Path("game/src/main.rook").write_text(code.replace("SHOW", """if this.steps == 9 { print(this.page.inspected()); quit() }
        menu.playClass(this.page, menu.classSet(), false)"""))
    Path("input").write_text("2 mouse=20,10\n4 mouse=20,10 f12\n5 mouse=20,10\n")
    checked = run(rook, "check", "game").stderr.replace("\\", "/")
    assert checked.count("warning") == 2, checked
    assert "menu.style:3:1: warning: this rule fits no element" in checked and "menu.style:5:1" in checked, checked
    os.environ["ROOK_WATCH"] = "1"
    text = run(rook, "run", "game", "--offline", "--headless", "--input", "input", "--frames", "20").stdout
    del os.environ["ROOK_WATCH"]
    assert text.startswith("button#play.big:hover\nmenu.ui:2\n- fill: #ff0000 menu.style:1\n- height: 30 menu.style:1\n"
                           "height: 40 menu.style:2\n"), text
    assert "\nwidth: 80 menu.ui:2\nfill: #102030 menu.ui:2\n" in text, text
    assert text.endswith("\n  column.menu\n>   button#play.big:hover\n"), text
    Path("input").write_text("2 mouse=20,10\n4 mouse=20,10 f12\n5 mouse=20,10\n6 mouse=20,10 f12\n7 mouse=20,10 pageup\n8\n")
    os.environ["ROOK_WATCH"] = "1"
    text = run(rook, "run", "game", "--offline", "--headless", "--input", "input", "--frames", "20").stdout
    del os.environ["ROOK_WATCH"]
    assert text.startswith("column.menu\n") and text.endswith("\n> column.menu\n    button#play.big:hover\n"), text
    run(rook, "run", "game", "--offline", "--headless", "--frames", "4", "--screenshot", "menu.png")
    color = Image.open("menu.png").convert("RGB").getpixel((4, 4))
    assert color == (0x20, 0x30, 0x40), color
    Path("game/assets/menu.ui").write_text('<desk><window id="play" class="menu" x="0" y="0" width="200" height="100"><meter label="Life"/></window></desk>')
    Path("game/src/main.rook").write_text(code.replace("SHOW", 'assert(menu.playWindow(this.page).title == "", "")'))
    run(rook, "run", "game", "--offline", "--headless", "--frames", "4", "--screenshot", "menu.png")
    image = Image.open("menu.png").convert("RGB")
    assert image.getpixel((100, 80)) == (0x20, 0x30, 0x40), image.getpixel((100, 80))
    assert image.getpixel((150, 43)) != (0x20, 0x30, 0x40), "the meter has room for its words"


def ui_parts():
    def part(name):
        case = repo / "tests/cases" / name
        run(rook, "build", case.with_suffix(".rook"), "--native", "-o", name)
        for cmd in ((rook, "run", case.with_suffix(".rook")), (f"./{name}",)):
            assert run(*cmd, "--headless", "--assets", repo / "examples/shared",
                       "--input", case.with_suffix(".input")).stdout == "ok\n"
    in_parallel([(part, "windows"), (part, "fields"), (part, "play")])


def page_project():
    Path("game/assets").mkdir(parents=True)
    shutil.copytree(repo / "examples/panels/src", "game/src")
    os.rename("game/src/lib.rook", "game/src/panels.rook")
    Path("game/rook.json").write_text('{"name": "game", "entry": "src/main.rook", "dependencies": {}}')
    Path("game/src/hud.rook").write_text('import panels as panels\n\n@generate panels.page("hud.ui", "hud.style", "parts.ui")\n')
    page = '<column>\n  <label id="health" class="{game.mood()}">Health {game.health}</label>\n%s</column>\n'
    parts = '<template name="stat" title="String" amount="Int">\n  <row><label id="line">{title}: {amount}</label></row>\n</template>\n'
    sheet = "$low: #ff0000;\n.sad { color: $low }\n.fine { color: #00ff00 }\n"

    def put(path, text):
        Path("next").write_text(text)
        os.replace("next", path)

    put("game/assets/hud.ui", page % "")
    put("game/assets/hud.style", sheet)
    put("game/assets/parts.ui", parts)
    code = """import fs
import game
import game.ui as ui
import hud as hud
class Game extends App {
    var health: Int = 7
    var steps: Int = 0
    var page: hud.Page = hud.load()
    var root: ui.Root = ui.Root()
    fn mood() -> String { return match this.health < 9 { true => "sad", false => "fine" } }
    override fn init() { hud.bind(this.page, this); this.root.add(this.page) }
    override fn update(dt: Float) {
        this.steps += 1
        this.root.place(0, 0, 300, 200)
        this.root.update()
        hud.bind(this.page, this)
        SHOW
    }
}
fn main() { run(Game(), 300, 200, "HUD", 1) }
"""
    show = 'fs.writeText("seen", "${hud.healthLabel(this.page).value} ${this.page.problem}")'
    put("game/src/main.rook", code.replace("SHOW", show))
    return page, parts, code, put


def page_errors():
    page, parts, code, put = page_project()

    def check(path, old, new, message):
        own = tempfile.mkdtemp(dir=".")
        shutil.copytree("game", own + "/game")
        text = Path(own, path).read_text()
        assert old in text, old
        Path(own, path).write_text(text.replace(old, new))
        result = run(rook, "check", own + "/game/src/main.rook", "--offline", code=1).stderr.replace("\\", "/")
        assert message in result, (message, result)

    extra = page % '  <stat id="gold" title="Gold" amount="{game.health * 2}"/>\n'
    put("game/assets/hud.ui", extra)
    in_parallel([
        (check, "game/assets/hud.ui", "{game.health}", "{game.helth}", "hud.ui:2:57: error: Game has no field 'helth'"),
        (check, "game/assets/hud.ui", "{game.health * 2}", "{game.mood()}", "hud.ui:3:"),
        (check, "game/assets/hud.ui", "<stat", "<stats", "hud.ui:3:3: error: unknown element <stats>"),
        (check, "game/assets/hud.ui", ' title="Gold"', "", "hud.ui:3:3: error: <stat> needs title"),
        (check, "game/assets/hud.ui", 'class="{game.mood()}"', 'class="sadd"', "hud.ui:2:22: error: no rule is for the class sadd"),
        (check, "game/assets/hud.ui", "{game.health}", "{game.health", "hud.ui:2:51: error: a { is not closed"),
        (check, "game/assets/hud.ui", "{game.health}", "{game.health +}", "hud.ui:2:"),
        (check, "game/assets/parts.ui", "{amount}", "{amonut}", "parts.ui:2:35: error: unknown variable 'amonut'"),
        (check, "game/assets/hud.style", "$low }", "$lwo }", "hud.style:2:"),
        (check, "game/assets/hud.style", "#00ff00", "gren", "hud.style:3:"),
    ])


def page_data():
    page, parts, code, put = page_project()
    extra = page % '  <stat id="gold" title="Gold" amount="{game.health * 2}"/>\n'

    def until(ready):
        limit = time.monotonic() + 60
        while not ready():
            assert game.poll() is None and time.monotonic() < limit, (seen(), Path("log").read_text())
            time.sleep(0.02)

    def seen():
        return Path("seen").read_text() if Path("seen").exists() else None

    with open("log", "w") as log:
        game = subprocess.Popen([rook, "run", "game", "--offline", "--watch", "--headless", "--frames", "1000000000"],
                                stdout=log, stderr=log)
        try:
            until(lambda: seen() == "Health 7 ")
            put("game/assets/hud.ui", (page % "").replace("{game.health}", "{game.health * 3}!"))
            until(lambda: seen() == "Health 21! ")
            put("game/assets/hud.ui", extra)
            put("game/src/main.rook", code.replace("SHOW", 'fs.writeText("seen", hud.goldLineLabel(this.page).value)'))
            until(lambda: seen() == "Gold: 14")
            put("game/assets/hud.ui", extra.replace("health * 2", "helth * 2"))
            until(lambda: "hud.ui:3:" in Path("log").read_text())
            until(lambda: seen() == "Gold: 14")
            put("game/assets/hud.ui", extra.replace("health * 2", "health * 5"))
            until(lambda: seen() == "Gold: 35")
            put("game/assets/parts.ui", parts.replace("{title}: ", "{title} = "))
            until(lambda: seen() == "Gold = 35")
            put("game/src/main.rook", code.replace("SHOW", 'if this.steps > 100 { print("done"); quit() }'))
            assert game.wait(60) == 0
        finally:
            game.kill()
    # Without a restart, the steps go on.
    assert "done" in Path("log").read_text() and "restart" not in Path("log").read_text(), Path("log").read_text()


def packs():
    def read(path):
        data = Path(path).read_bytes()
        assert data[:4] == b"CSTL"
        start = 8 + int.from_bytes(data[4:8], "little")
        return json.loads(data[8:start]), data[start:]

    def write(path, index, content=b"", length=None):
        head = json.dumps(index).encode()
        Path(path).write_bytes(b"CSTL" + (len(head) if length is None else length).to_bytes(4, "little") + head + content)

    Path("demo/src").mkdir(parents=True)
    assets = Path("demo/assets")
    (assets / "sub").mkdir(parents=True)
    Path("demo/rook.json").write_text('{"name": "demo", "entry": "src/main.rook", "dependencies": {}}')
    Path("demo/src/main.rook").write_text("""import game
import game.assets as assets
import game.audio as audio
import game.graphics as gfx
fn main() {
    window(8, 8, "packs", 1)
    for name in ["a.txt", "sub/b.txt", "c.txt"] { print(assets.readText(name)) }
    print(gfx.imageWidth(texture("tile.png")))
    let music = audio.stream("song.wav")
    let voice = music.play()
    voice.seek(1.0)
    present()
}
""")
    for name, text in (("a.txt", "one"), ("sub/b.txt", "same"), ("c.txt", "same")):
        (assets / name).write_text(text)
    Image.new("RGBA", (3, 1)).save(assets / "tile.png")
    shutil.copy(repo / "examples/shared/theme.wav", assets / "song.wav")
    (assets / "look.rksl").write_text(
        "shader Look { fragment fn main(input: SpriteInput) -> Vec4 { return input.color } }")
    flags = ["--headless", "--frames", 2]
    run(rook, "bundle", "demo", "-o", "v1")
    assert sorted(path.name for path in Path("v1").iterdir() if path.name != "lib") == ["demo", "game.pak"]
    index, content = read("v1/game.pak")
    names = [entry[0] for entry in index]
    assert names == sorted(names) and "assets/sub/b.txt" in names, names
    assert content.count(b"same") == 1, "equal files are stored once"
    assert run("v1/demo", *flags).stdout == "one\nsame\nsame\n3\n"
    run(rook, "bundle", "demo", "-o", "again")
    assert Path("again/game.pak").read_bytes() == Path("v1/game.pak").read_bytes()

    # Only changes enter a patch, and the next patch builds on the one before.
    (assets / "a.txt").write_text("two")
    run(rook, "bundle", "demo", "-o", "p1", "--patch", "v1/game.pak")
    assert [entry[0] for entry in read("p1/game1.pak")[0]] == ["assets/a.txt"]
    shutil.copytree("v1", "player")
    shutil.copytree("p1", "player", dirs_exist_ok=True)
    assert run("player/demo", *flags).stdout.startswith("two\nsame\n")
    (assets / "c.txt").unlink()
    (assets / "new.txt").write_text("new")
    run(rook, "run", "demo", *flags, code=1)
    run(rook, "bundle", "demo", "-o", "p2", "--patch", "player/game.pak")
    assert read("p2/game2.pak")[0][1:] == [["assets/c.txt", -1]] and not Path("p2/game1.pak").exists()
    shutil.copytree("p2", "player", dirs_exist_ok=True)
    assert "c.txt" in run("player/demo", *flags, code=1).stderr
    unchanged = run(rook, "bundle", "demo", "-o", "p3", "--patch", "player/game.pak")
    assert "No asset changed" in unchanged.stdout and not list(Path("p3").glob("*.pak"))

    # A folder lies on top of every pack.
    Path("player/assets").mkdir()
    for name in ("a.txt", "c.txt"):
        Path("player/assets", name).write_text("folder")
    assert run("player/demo", *flags).stdout.startswith("folder\nsame\nfolder\n")

    good = Path("v1/game.pak").read_bytes()
    size = len(content)
    for damaged, message in [
        (b"", "no index"), (b"CSTL", "no index"), (good[:20], "index is cut off"), (good[:-1], "outside the file"),
        ((["x"],), "index is invalid"), (([["assets/a.txt", "3"]],), "index is invalid"),
        (([["assets/a.txt", 3.5]],), "index is invalid"), (([["assets/a.txt", 3, -1]],), "index is invalid"),
        (([["assets/a.txt", -2]],), "outside the file"), (([["assets/a.txt", size + 1]],), "outside the file"),
        (([["assets/a.txt", 3, 0, size - 2]],), "outside the file"),
        (([["assets/a.txt", 3, 0, 2**63]],), "outside the file"),
        (([["assets/a.txt", 2**62], ["assets/b.txt", 2**62]],), "outside the file"),
        (([["assets/../a.txt", 1]],), "unsafe name"), (([["assets//etc/passwd", 1]],), "unsafe name"),
        (([["assets/", 1]],), "unsafe name"), (([["assets/a.txt", 3, 1]],), "wrong checksum"),
        (([], b"", 2**32 - 1), "index is cut off"),
    ]:
        if isinstance(damaged, bytes):
            Path("v1/game.pak").write_bytes(damaged)
        else:
            write("v1/game.pak", damaged[0], *(damaged[1:] or [content]))
        failed = run("v1/demo", *flags, code=1).stderr
        assert "game.pak is damaged: " in failed and message in failed, (damaged[:1], failed)
    assert "is not a pack" in run(rook, "bundle", "demo", "-o", "p4", "--patch", "v1/demo", code=1).stderr
    (assets / "look.rksl").write_text("shader Broken {")
    assert "look.rksl" in run(rook, "bundle", "demo", "-o", "p5", code=1).stderr


def panel():
    path = source("""import game
import game.debug as debug
import game.graphics as gfx
import game.input as input
import game.system as system
import game.touch as touch
import strings

class Demo extends App {
    var log: [String] = []
    var last: String = ""
    fn note(line: String) { this.log.push("${frame()} ${line}") }
    override fn update(dt: Float) {
        debug.command("give", fn(args: [String]) {
            this.note("give ${args.length} ${strings.join(args, "|")}")
            debug.reply("done")
        })
        if frame() < 20 { debug.command("gone", fn(args: [String]) { this.note("gone") }) }
        for key in ["a", "f1", "escape", "mouse1", "mouse3", "backspace"] {
            if pressed(key) { this.note(key) }
            if released(key) { this.note("up " + key) }
        }
        if mouseWheelY() != 0 { this.note("wheel ${mouseWheelY()}") }
        if input.typedText() != "" { this.note("text " + input.typedText()) }
        if touch.count() > 0 { this.note("fingers ${touch.count()}") }
    }
    override fn draw() {
        clear(0)
        gfx.push()
        gfx.opacity(0.3)
        rect(0, 0, 10, 10, debug.tuneColor("sky", 0x336699))
        gfx.clip(0, 0, 10, 10)
        camera(300, 50)
        let sky = debug.tuneColor("sky", 0x336699)
        let gravity = debug.tune("gravity", 900, 0, 2000)
        let lives = debug.tuneInt("lives", 3, 1, 9)
        let fog = debug.tuneBool("fog", true)
        let speed = debug.tune("speed", 0.25)
        let values = "${sky} ${gravity} ${lives} ${fog} ${speed}"
        if this.last != values { this.last = values; this.note(values) }
        if frame() % 2 == 0 { gfx.pop() } else { rect(0, 0, 9, 9, 0xffffff); gfx.pop() }
    }
}
fn main() {
    let demo = Demo()
    run(demo, 320, 180, "panel", 1)
    for line in demo.log { print(line) }
    print(system.clipboard())
}
""")

    def play(steps, frames=60, env=None, command=(rook, "run", path), extra=()):
        Path("steps.input").write_text("\n".join(steps))
        own = {key: value for key, value in os.environ.items() if key not in ("CASTREL_PANEL", "ROOK_RUN")}
        p = subprocess.run([str(x) for x in (*command, "--headless", "--frames", frames, "--input", "steps.input",
                                             *extra)],
                           env=own | ({"CASTREL_PANEL": "1"} if env is None else env),
                           capture_output=True, text=True, timeout=60)
        assert p.returncode == 0, p.stderr
        return p.stdout.splitlines(), p.stderr

    # The panel covers the right half. Below its bar and the command line, the rows start at 28:
    # sky is 44 tall, gravity and lives 22, fog 16 and speed 22.
    start = "0 3368601 900 3 true 0.25"
    keys = ["2 f1", "3", "5 mouse=200,60 mouse1", "6 mouse=200,60", "8 a text=x wheelup", "9"]
    seen = ["2 f1", "3 up f1", "5 mouse1", "6 up mouse1", "8 a", "8 wheel 1", "8 text x", "9 up a"]
    run(rook, "bundle", path, "-o", "release")
    program = next(item for item in Path("release").iterdir() if item.is_file() and item.suffix != ".dll")
    for env, command in (({}, (rook, "run", path)), ({"CASTREL_PANEL": "0"}, (rook, "run", path)),
                         ({}, (program,))):
        out, errors = play(keys, env=env, command=command)
        assert out == [start, *seen, ""], out

    # Values: a track runs from 166 to 314, so its middle is at 240.
    out, errors = play([
        "2 f1", "3",
        "4 mouse=240,88 mouse1", "5 mouse=314,88 mouse1", "6 mouse=20,170 mouse1", "7 mouse=314,88 mouse1", "8",
        "10 mouse=314,110 mouse1", "11",
        "13 mouse=200,124 mouse1", "14",
        "16 mouse=240,144 mouse1", "17",
        "19 mouse=166,44 mouse1", "20",
        "22 mouse=250,4 mouse1", "23",
        "25 mouse=300,88 mouse1", "26",  # Its line of text moved the rows by 12.
        "28 mouse=280,4 mouse1", "29",
        "31 mouse=310,4 mouse1", "32", "34 mouse=310,4 mouse1", "35"])
    assert out == [
        start, "4 3368601 1000 3 true 0.25", "5 3368601 2000 3 true 0.25", "6 3368601 0 3 true 0.25",
        "7 3368601 2000 3 true 0.25", "10 3368601 2000 9 true 0.25", "14 3368601 2000 9 false 0.25",
        "16 3368601 2000 9 false 0.5", "19 26265 2000 9 false 0.5", "25 26265 900 9 false 0.5",
        "28 3368601 900 3 true 0.25",
        "34 mouse1", "35 up mouse1",
        'debug.tuneColor("sky", 0x006699)', 'debug.tune("gravity", 2000, 0, 2000)',
        'debug.tuneInt("lives", 9, 1, 9)', 'debug.tuneBool("fog", false)', 'debug.tune("speed", 0.5, 0, 1)', ""], out
    assert 'debug.tune("speed", 0.5, 0, 1)' in errors

    # The game keeps its input outside the panel and while no command is typed.
    out, errors = play([
        "2 f1", "3", "4 a mouse=20,20 mouse1 wheelup", "5 mouse=200,100 wheelup", "6 mouse=200,100 mouse3", "7",
        "9 mouse=200,20 mouse1", "10",
        "11 a text=gx", "12 backspace", "13 text=ive%203%20\"iron%20key\"", "14 enter", "15",
        "17 text=gone", "18", "22 enter", "23",
        "150 up", "151", "152 up", "153", "154 enter", "155", "157 text=nope", "158 enter", "159",
        "161 text=gi", "162 tab", "163 enter", "164",
        "166 escape", "167", "169 a", "170", "172 f1", "173", "175 a text=y", "176"], frames=180)
    assert out == [
        start, "4 a", "4 mouse1", "4 wheel 1", "5 up a", "5 up mouse1", "6 mouse3", "7 up mouse3",
        "14 give 2 3|iron key", "154 give 2 3|iron key", "163 give 0 ",
        "169 a", "170 up a", "175 a", "175 text y", "176 up a", ""], out
    assert 'gone did not run' in errors and 'No command: nope' in errors and "done" in errors, errors

    # A tap with three fingers opens it, but resting or moving fingers do not.
    three = "touch0=20,20 touch1=40,60 touch2=60,90"
    for tap, works in ((["5 touch0=20,20", f"7 {three}", "9 touch1=40,60", "10"], True),
                       ([f"5 {three}", "12"], True), (["5 touch0=20,20 touch1=40,60", "9"], False),
                       ([f"5 {three} touch3=70,99", "9"], False),
                       ([f"5 {three}", "7 touch0=80,20 touch1=40,60 touch2=60,90", "9"], False),
                       (["2 touch0=20,20", f"14 {three}", "40"], False)):
        out, errors = play([*tap, "50 touch0=240,88", "52 touch0=240,88 touch1=20,170", "53 touch1=20,170", "54"], 70)
        assert any("1000" in line for line in out) == works, (tap, out)
        assert ("50 fingers 1" in out, "52 fingers 1" in out) == ((False, True) if works else (True, False)), out

    # It does not disturb what the game had set and drawn.
    for renderer in ("software", "gl") if sys.platform == "linux" else ("software",):
        if renderer == "gl":
            os.environ |= {"SDL_VIDEO_DRIVER": os.environ["CASTREL_TEST_DRIVER"], "LIBGL_ALWAYS_SOFTWARE": "1"}
        shots = []
        for steps in (["2 f1", "3 mouse=200,20 mouse1", "4"], ["2"]):
            play(steps, 10, extra=("--renderer", renderer, "--screenshot", "p.png"))
            shots.append(Image.open("p.png").convert("RGB"))
        assert shots[0].crop((0, 0, 160, 180)).tobytes() == shots[1].crop((0, 0, 160, 180)).tobytes()
        assert [shot.getpixel((165, 5)) for shot in shots] == [(0x2a, 0x30, 0x42), (0, 0, 0)]

    # A new number in the code, such as after a reload, wins over the panel.
    path = source("""import game
import game.debug as debug
fn main() {
    window(320, 180, "x", 1)
    while running() {
        var value = 0.2
        if frame() >= 20 { value = 0.7 }
        let now = debug.tune("x", value)
        if frame() == 10 || frame() == 30 { print(now) }
        present()
    }
}
""")
    assert play(["2 f1", "4 mouse=240,30 mouse1", "5"], 40, command=(rook, "run", path))[0] == ["0.5", "0.7"]

    for call, message in (('debug.tune("x", 1, 2, 2)', "range of 'x' is empty"),
                          ('debug.command("a b", fn(args: [String]) {})', "a name is one word")):
        bad = source(f'import game\nimport game.debug as debug\nfn main() {{ window(8, 8, "x", 1); {call}; present() }}')
        with_panel = os.environ | {"CASTREL_PANEL": "1"}
        p = subprocess.run([rook, "run", bad, "--headless", "--frames", "1"], env=with_panel, capture_output=True, text=True)
        assert p.returncode == 1 and message in p.stderr, p.stderr


def convert():
    os.environ["CASTREL_ASSET_CACHE"] = str(Path("cache").resolve())
    Path("demo/src").mkdir(parents=True)
    assets = Path("demo/assets")
    (assets / "sfx").mkdir(parents=True)
    Path("demo/src/main.rook").write_text("""import game
import game.audio as audio
import game.assets as assets
fn main() {
    window(300, 80, "convert", 1)
    let files = assets.AssetManager()
    clear(0x336699)
    var x = 0
    for name in ["alpha", "palette", "gray", "wide", "photo", "gamma"] {
        files.texture(name + ".png").draw(x, 0, 1)
        x += 48
    }
    for name in ["mono", "stereo", "low", "sfx/keep"] {
        let sound = audio.load(name + ".wav")
        print(sound.duration())
        sound.play()
    }
    let level = assets.readText("level.json")
    present()
}
""")

    def manifest(settings):
        Path("demo/rook.json").write_text(json.dumps(
            {"name": "demo", "entry": "src/main.rook", "dependencies": {}, "assets": settings}))

    def tone(path, channels, rate, frames):
        data = b"".join(struct.pack("<h", int(12000 * math.sin(i * (c + 1) * 0.05)))
                        for i in range(frames) for c in range(channels))
        path.write_bytes(b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt " + struct.pack(
            "<IHHIIHH", 16, 1, channels, rate, rate * channels * 2, channels * 2, 16)
            + b"data" + struct.pack("<I", len(data)) + data)

    size = (40, 40)
    pixels = [(x * 6, y * 6, (x * y) % 256, 255) for y in range(40) for x in range(40)]
    alpha = [(r, g, b, (r + g) % 256) for r, g, b, _ in pixels]
    images = {
        "alpha": ("RGBA", alpha), "photo": ("RGB", [p[:3] for p in pixels]),
        "palette": ("RGBA", [((i % 7) * 30, 0, 200, 0 if i % 7 == 0 else 255) for i in range(1600)]),
        "gray": ("L", [i % 256 for i in range(1600)]), "wide": ("LA", [(i % 256, i // 7 % 256) for i in range(1600)]),
        "gamma": ("RGB", [p[:3] for p in pixels]),
    }
    for name, (mode, values) in images.items():
        image = Image.new(mode, size)
        image.putdata(values)
        info = PngInfo()
        if name == "gamma":
            info.add(b"gAMA", struct.pack(">I", 100000))
        image.save(assets / f"{name}.png", compress_level=0, pnginfo=info)
    tone(assets / "mono.wav", 1, 44100, 44100)
    tone(assets / "stereo.wav", 2, 48000, 30011)
    tone(assets / "low.wav", 1, 11025, 9000)
    tone(assets / "sfx/keep.wav", 1, 44100, 5000)
    (assets / "broken.png").write_bytes(b"not a picture")
    (assets / "tiny.wav").write_bytes(b"RIFF")
    (assets / "level.json").write_text('{"tiles": "tiny.wav"}')

    def unpack(path):
        data = Path(path).read_bytes()
        start = 8 + int.from_bytes(data[4:8], "little")
        files, at = {}, start
        for name, size, *_ in json.loads(data[8:start]):
            files[name.removeprefix("assets/")] = data[at:at + size]
            at += size
        return files

    source = {path.relative_to(assets).as_posix(): path.read_bytes()
              for path in assets.rglob("*") if path.is_file()}
    manifest({})
    run(rook, "bundle", "demo", "-o", "plain")
    assert unpack("plain/game.pak") == source and not Path("cache").exists()
    manifest({"ogg": True, "png": True, "keep": ["sfx/", "photo.png"]})
    built = run(rook, "bundle", "demo", "-o", "small")
    made = unpack("small/game.pak")
    for name in ("sfx/keep.wav", "photo.png", "broken.png", "tiny.wav", "level.json"):
        assert made[name] == source[name], name
    for name in ("mono.wav", "stereo.wav", "low.wav"):
        assert made[name].startswith(b"OggS") and len(made[name]) < len(source[name]) / 2, name
    for name, (mode, values) in images.items():
        png = made[name + ".png"]
        assert name == "photo" or len(png) < len(source[name + ".png"]), name
        if name != "gamma":
            image = Image.open(io.BytesIO(png)).convert("RGBA")
            assert image.tobytes() == Image.open(assets / f"{name}.png").convert("RGBA").tobytes(), name
    assert "before conversion" in built.stderr and "stereo.wav" in built.stderr, built.stderr
    unnamed = built.stderr.split("Not named in the code")[1]
    assert "broken.png" in unnamed and "tiny.wav" not in unnamed and "level.json" not in unnamed, unnamed
    flags = ["--headless", "--frames", 1, "--screenshot"]
    plain, small = run("plain/demo", *flags, "plain.png"), run("small/demo", *flags, "small.png")
    assert plain.stdout == small.stdout != ""
    assert Path("plain.png").read_bytes() == Path("small.png").read_bytes()

    # A second build takes the results from the cache, and the bytes do not depend on it.
    stamp = {path.name: path.stat().st_ino for path in Path("cache").iterdir()}
    assert len(stamp) == 10, stamp
    run(rook, "bundle", "demo", "-o", "again")
    assert stamp == {path.name: path.stat().st_ino for path in Path("cache").iterdir()}
    for path in Path("cache").iterdir():
        path.write_bytes(b"damaged")
    run(rook, "bundle", "demo", "-o", "fresh")
    assert unpack("again/game.pak") == unpack("fresh/game.pak") == made

    for settings, message in [({"mp3": True}, "unknown field 'mp3'"), ({"ogg": 1}, "true or false for 'ogg'"),
                              ({"keep": "sfx"}, "needs a list"), ({"png": True, "keep": ["sfy/"]}, "names sfy/")]:
        manifest(settings)
        assert message in run(rook, "bundle", "demo", "-o", "bad", code=1).stderr
        shutil.rmtree("bad", ignore_errors=True)


def game():
    def play(*args):
        # Every run starts without a saved record.
        os.environ["XDG_DATA_HOME"] = tempfile.mkdtemp(dir=Path.cwd())
        return run(*args)

    replay = game_dir / "perfect.input"
    flags = ["--headless", "--frames", "550", "--input", replay, "--screenshot"]
    expected = "Platformer cleared\n"
    assert play(rook, "run", game_dir, *flags, "vm.png").stdout == expected
    run(rook, "build", game_dir, "-o", "demo.rbc")
    assert play(vm, "demo.rbc", "--assets", game_dir / "assets", *flags, "rbc.png").stdout == expected
    run(rook, "bundle", game_dir, "-o", "release")
    if sys.platform == "linux" and "libSDL3.so" in run("ldd", rook).stdout:
        libraries = run("ldd", "release/platformer").stdout
        assert re.search(r"libSDL3\S* => .*/release/lib/", libraries), libraries
    assert play("release/platformer", *flags, "aot.png").stdout == expected
    image = Path("vm.png").read_bytes()
    assert image.startswith(b"\x89PNG") and len(image) > 5000
    assert image == Path("aot.png").read_bytes() == Path("rbc.png").read_bytes()
    play("release/platformer", "--frames", "4", "--input", replay, "--screenshot", "start.png")
    assert image != Path("start.png").read_bytes()
    Path("pause.input").write_text("0 enter\n1\n3 p\n4\n8 p\n9\n10 r\n")
    for n in (4, 10, 14):
        options = ["--headless", "--frames", n, "--input", "pause.input", "--screenshot"]
        run(rook, "run", game_dir, *options, f"state{n}.png")
        run("release/platformer", *options, "aot.png")
        assert Path("aot.png").read_bytes() == Path(f"state{n}.png").read_bytes()
    assert Path("state4.png").read_bytes() != Path("state10.png").read_bytes()
    touch = ["--headless", "--input", game_dir / "touch.input", "--screenshot"]
    assert play(rook, "run", game_dir, "--frames", 550, *touch, "touch.png").stdout == expected
    assert play("release/platformer", "--frames", 550, *touch, "aot.png").stdout == expected
    assert Path("touch.png").read_bytes() == Path("aot.png").read_bytes()
    # A real SDL audio callback and video surface via the dummy drivers.
    path = source('fn main() { window(16,16,"test",1); tone(220,0.05); play(sound("chime.wav"),0.2); present() }')
    run(rook, "run", path, "--assets", game_dir / "assets", "--frames", 1)
    path = source('fn main() { window(16,16,"test",1); texture("../rook.json") }')
    assert "asset unavailable" in run(rook, "run", path, "--assets", game_dir / "assets", "--headless", code=1).stderr
    Path("broken").mkdir()
    Path("broken/bad.png").write_text("no picture")
    path = source('import game.assets as assets\nfn main() { window(8, 8, "", 1)\nlet files = assets.AssetManager()\n'
                  'let ticket = files.preload(assets.TEXTURE, "bad.png")\n'
                  'while ticket.error() == "" { present() }\nprint(files.ready()) }')
    result = run(rook, "run", path, "--assets", "broken", "--headless", "--frames", "100000")
    assert result.stdout == "false\n" and result.stderr.count("cannot load bad.png: ") == 1, result.stderr


def runner():
    project = repo / "examples/runner"
    perfect = project / "perfect.input"
    shutil.copytree(project / "assets", "assets")
    run(rook, "build", project, "-o", "out/runner.rbc")
    bad = run(rook, "bundle", "out/runner.rbc", "-o", "assets/nested", code=1)
    assert "outside assets" in bad.stderr
    run(rook, "bundle", "out/runner.rbc", "-o", "game")
    assert Path("game/game.pak").is_file() and not Path("game/assets").exists()
    run(rook, "bundle", "out/runner.rbc", "-o", "loose", "--loose")
    assert Path("loose/assets/horizon.png").read_bytes() == Path("assets/horizon.png").read_bytes()
    commands = ((rook, "run", project), (vm, "out/runner.rbc"), ("game/runner",))
    Path("idle.input").write_text("0 space\n1\n")
    Path("pause.input").write_text("0 space\n1\n3 p\n4\n42 p\n43\n")

    def replay(command, frames, controls, expected=""):
        output = run(*command, "--headless", "--frames", frames, "--input", controls,
                     "--screenshot", "result.png")
        assert output.stdout == expected, output.stdout
        return Path("result.png").read_bytes()

    for n, keys, msg in (
        (315, perfect, ""),
        (820, perfect, "Runner clear\n"),
        (660, "idle.input", "Runner down\n"),
    ):
        images = [replay(command, n, keys, msg) for command in commands]
        assert len(images[0]) > 5000 and images[0] == images[1] == images[2]
    assert replay(commands[0], 10, "pause.input") == replay(commands[2], 40, "pause.input")
    assert replay(commands[2], 80, "pause.input") == replay(commands[0], 41, "idle.input")


def graphics():
    scene = repo / "examples/towers.rook"
    run(rook, "build", scene, "--native", "-o", "towers")
    for frames in (1, 8):
        flags = ["--headless", "--frames", frames, "--screenshot"]
        run(rook, "run", scene, *flags, f"view{frames}.png")
        run("./towers", *flags, "native.png")
        assert Path(f"view{frames}.png").read_bytes() == Path("native.png").read_bytes()
    assert Path("view1.png").read_bytes() != Path("view8.png").read_bytes()
    near = "triangle3D(-1,-1,2, 0,1,2, 1,-1,2, 20, 0xff0000)"
    far = "triangle3D(-2,-2,4, 0,2,4, 2,-2,4, 20, 0x00ff00)"
    crossing = "triangle3D(-1,-1,2, 0,1,-1, 1,-1,2, 20, 0x0000ff)"
    def render(index, *calls):
        path = source('fn main() { window(32,32,"z",1); clear(0); ' + '; '.join(calls) + '; present() }')
        run(rook, "run", path, "--headless", "--screenshot", f"z{index}.png")
        return Path(f"z{index}.png").read_bytes()
    assert render(0, near, far) == render(1, far, near) == render(2, near)
    assert render(3, far) != render(4, near)
    assert render(5, crossing) != render(6, "clear(0)")
    assert render(7, near, "clear(0)", far) == render(8, far)

    # Cover all three pixel centers of a one-pixel right triangle. The
    # closed box must include its maximum coordinates in either winding.
    small = "triangle3D(-0.5,0.5,1, 0.5,0.5,1, -0.5,-0.5,1, 1, 0xffffff)"
    flipped = "triangle3D(0.5,0.5,1, -0.5,0.5,1, -0.5,-0.5,1, 1, 0xffffff)"
    assert render(9, small) == render(10, flipped)
    with Image.open("z9.png") as image:
        assert {(x, y) for x in range(32) for y in range(32) if image.getpixel((x, y))[0]} == {
            (15, 15), (15, 16), (16, 15)}
    assert render(11, "triangle3D(-0.4,0.4,1, 0.4,0.4,1, -0.4,-0.4,1, 1, 0xffffff)") == render(12, "clear(0)")

    indexed = repo / "examples/gpu-scene.rook"
    assets = repo / "examples/gpu-scene/assets"
    run(rook, "build", indexed, "-o", "indexed.rbc")
    run(rook, "build", indexed, "--native", "-o", "indexed")
    scene_flags = ["--headless", "--frames", 1, "--renderer", "software",
                   "--assets", assets, "--screenshot"]
    paths = []
    for index, command in enumerate(((rook, "run", indexed), (vm, "indexed.rbc"),
                                     ("./indexed",))):
        path = f"indexed-{index}.png"
        run(*command, *scene_flags, path)
        paths.append(Path(path).read_bytes())
    assert paths[0] == paths[1] == paths[2]


with tempfile.TemporaryDirectory(prefix="rook test ") as tmp:
    os.chdir(tmp)
    globals()[suite]()
