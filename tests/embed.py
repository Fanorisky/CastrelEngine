#!/usr/bin/env python3
"""A game that shows its picture inside another program."""
import os
from pathlib import Path
import concurrent.futures
import signal
import subprocess
import sys
import tempfile
import time

from PIL import Image, ImageChops

rook, vm, *one = sys.argv[1:]

GAME = """import env
import game
import game.display as display
import game.graphics as gfx
import game.input as input
import strings
class Demo extends App {
    var changed: Bool = false
    var lastDraw: Int = -1
    override fn init() {
        gfx.scaleMode(env.args()[0])
        if env.args()[0] == "window" { gfx.sharp(); if env.args().length > 1 { gfx.windowZoom(strings.parseFloat(env.args()[2]) ?? 1) } }
        input.cursorShape("hand")
    }
    fn note(line: String) { print(line) }
    override fn pause() { this.note("pause") }
    override fn resize(w: Int, h: Int) { this.note("size ${w} ${h}") }
    override fn update(dt: Float) {
        for key in ["a", "f5", "escape", "mouse1", "shift"] {
            if pressed(key) { this.note("${key} ${mouseX()} ${mouseY()}") }
            if released(key) { this.note("up ${key}") }
        }
        if mouseWheelY() != 0 { this.note("wheel ${mouseWheelY()}") }
        if input.typedText() != "" { this.note("text ${input.typedText()}") }
        if pressed("a") { this.changed = true }
        if pressed("q") { assert(false, "broken game") }
    }
    override fn draw() {
        if frame() > this.lastDraw + 1 { this.note("draw resumed") }
        this.lastDraw = frame()
        clear(match this.changed { true => 0x409020, false => 0x203040 })
        for i in 0..20 {
            gfx.disk(30 + i * 13, 20 + i * 37 % 140, 7.5, gfx.Color(0xff8800 + i * 5))
            gfx.thickLine(0, i * 9, 300, i * 5 + 20, 0.7, gfx.Color(0x66ccff))
        }
        text("sharp", 10, 10, 0xffffff, 1)
        if env.args().length > 1 && frame() == 3 { _ = display.screenshot(env.args()[1]); quit() }
    }
    override fn drawUI() { assert(this.lastDraw == frame(), "drawUI and draw stay together") }
}
fn main() {
    let config = GameConfig(320, 180, "Demo é", 1)
    config.skipHiddenDraws = env.args()[0] == "window"
    config.resizable = true
    config.quitOnEscape = false
    if env.args().length > 1 && env.args()[0] == "window" { config.width = 480; config.height = 270 }
    runWithConfig(Demo(), config)
}
"""

HOST = """import bytes
import env
import game
import game.display as display
import game.embed as embed
import game.graphics as gfx
import process
import strings

class Tool extends App {
    var hosts: [embed.Host] = []
    var games: [process.Process] = []
    var width: Int = 480
    var height: Int = 270
    var scale: Float = 1.5
    var kept: [String] = []
    var at: Int = 0
    var since: Int = 0
    var held: Int = 0
    override fn init() {
        gfx.scaleMode("window")
        gfx.sharp()
        this.scale = strings.parseFloat(env.args()[5]) ?? 0
        let host = embed.Host()
        this.hosts.push(host)
        assert(!host.resize(0, 10) && !host.resize(100000, 100000) && host.resize(this.width, this.height, this.scale), "size")
        assert(!host.attached() && host.title() == "" && host.image == 0, "no game yet")
        match process.start(env.args()[0], ["run", env.args()[1], "--renderer", env.args()[2], "--", env.args()[3]], ".") {
            Ok(program) => { this.games = [program] }
            Err(message) => { assert(false, message) }
        }
        host.launched()
    }
    fn next(done: Bool) { if done { this.at += 1; this.since = frame() } }
    fn waited(count: Int) -> Bool { return frame() - this.since > count }
    override fn update(dt: Float) {
        let host = this.hosts[0]
        host.update()
        let over = this.at >= 3 && this.at < 6
        host.send(this.at >= 3 && this.at < 7, over, 150, 90, this.kept)
        assert(frame() < 1200, "stuck at ${this.at}")
        match this.at {
            0 => { this.next(host.attached() && host.frames() > 5 && host.width() == 480) }
            1 => {
                assert(host.title() == "Demo é" && host.height() == 270, "the game says what it is")
                if this.waited(3) {
                    print("shared ${host.sharedTexture()}")
                    assert(display.screenshot("tab.png"), "saved")
                    this.next(true)
                }
            }
            2 => { host.cursor(); print("ready"); this.next(true) }
            3 => {
                // Another key for each few frames, as a hand would.
                if this.waited(60) { this.kept = ["f5", "key.f5"]; print("kept") }
                this.next(this.waited(160))
            }
            4 => { if this.kept.length > 0 { print("free") } this.kept = []; this.next(this.waited(10)) }
            5 => {
                if this.waited(40) { assert(display.screenshot("changed.png"), "saved"); this.next(true) }
            }
            6 => {
                host.watch(true)
                match host.timings() {
                    Some(seen) => { if seen.frames.length >= 10 {
                        assert(seen.times.fps > 0 && seen.stages.length == 6 && seen.frames[0].millis > 0, "times of the game")
                        assert(seen.p95 > 0 && seen.p99 >= seen.p95 && seen.allocations > 0, "frame summary")
                        let old = embed.Timings(seen.times, seen.likely, seen.wanted, seen.recording,
                                                seen.memory, seen.stages, seen.own, seen.frames)
                        assert(old.p95 < 0 && old.frames.length == seen.frames.length, "original Timings arguments")
                        print("readbacks ${seen.previewReadbacks}")
                        host.watch(false)
                        this.next(true)
                    } }
                    None => {}
                }
            }
            7 => { this.width = 600; this.height = 200; assert(host.resize(600, 200, 1), "larger"); this.next(host.width() == 600) }
            8 => { host.pause(true); this.next(this.waited(20)) }
            9 => { this.held = host.frames(); host.step(); this.next(true) }
            10 => { if this.waited(20) { assert(host.frames() == this.held + 1, "one step gives one frame, not ${host.frames() - this.held}"); this.next(true) } }
            11 => { assert(host.resize(500, 300, 1), "a new size"); this.next(this.waited(20)) }
            12 => { assert(host.width() == 500, "a paused game follows the size too"); host.pause(false); this.next(true) }
            13 => { this.next(host.frames() > this.held + 20) }
            14 => {
                host.preview(0.5, 30)
                if host.width() == 250 {
                    print("shared ${host.sharedTexture()}")
                    assert(host.height() == 150 && host.displayWidth() == 500 && host.displayHeight() == 300, "half-size picture, same area")
                    host.preview(1, 0)
                    this.next(true)
                }
            }
            15 => { if this.waited(12) { this.held = host.frames(); this.next(true) } }
            16 => {
                if this.waited(12) {
                    assert(host.frames() == this.held, "no hidden copies")
                    host.preview()
                    this.next(true)
                }
            }
            17 => { this.next(host.width() == 500 && host.frames() > this.held) }
            18 => {
                print("shared ${host.sharedTexture()}")
                if env.args()[4] == "close" { host.close(); host.close(); assert(!host.open() && !host.resize(5, 5), "closed") }
                if env.args()[4] == "die" { print("dying") }
                this.next(true)
            }
            _ => { if env.args()[4] == "close" { this.next(true); if !this.games[0].running() { quit() } } }
        }
        for program in this.games {
            let text = match bytes.decodeUtf8(program.read()) { Ok(text) => text, Err(_) => "?" }
            if text != "" { print(text) }
            let errors = match bytes.decodeUtf8(program.readErrors()) { Ok(text) => text, Err(_) => "?" }
            if errors != "" { print("errors: ${errors}") }
        }
    }
    override fn draw() { clear(0); if this.hosts[0].open() { this.hosts[0].draw(0, 0) } }
}
fn main() { run(Tool(), 640, 400, "Tool", 1) }
"""
# Notes of the graphics driver are not errors of the game.
os.environ["EGL_LOG_LEVEL"] = "fatal"


def replay():
    """Ready comes at an unknown frame, so every key repeats in cycles of 90 frames."""
    lines = []
    for start in range(0, 1200, 90):
        lines += [f"{start + 5} a", f"{start + 6}", f"{start + 10} mouse1", f"{start + 12}",
                  f"{start + 20} text=h%C3%A9", f"{start + 21}", f"{start + 25} wheelup", f"{start + 26}",
                  f"{start + 60} f5", f"{start + 62}"]
    return "\n".join(lines) + "\n"


def games():
    """The games of this test that still run."""
    found = []
    for process in Path("/proc").glob("[0-9]*"):
        try:
            words = (process / "cmdline").read_bytes().split(b"\0")
            if b"demo.rk" in words and b"host.rk" not in words and (process / "cwd").resolve() == Path.cwd():
                found.append(process.name)
        except OSError:
            pass
    return found


def blocks(host):
    folder = Path("/dev/shm")
    return [item.name for item in folder.glob(f"castrel-{host}-*")] if folder.exists() else []


def same(left, right):
    a, b = Image.open(left).convert("RGB"), Image.open(right).convert("RGB")
    b = b.crop((0, 0) + a.size)
    difference = ImageChops.difference(a, b).getbbox()
    assert difference is None, (left, right, difference)


def show(renderer, mode, end, scale, game):
    # Run alone in a window, for the picture that the tab has to match.
    alone = [rook, "run", "demo.rk", "--renderer", renderer, "--", mode, "alone.png", scale]
    if mode == "window" and renderer == "gl":
        subprocess.run(alone, check=True, timeout=60, capture_output=True)
    Path("host.input").write_text(replay())
    command = [rook, "run", "host.rk", "--renderer", renderer, "--input", "host.input", "--",
               rook, "demo.rk", game, mode, end, scale]
    host = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if end == "die":
        text = ""
        for line in host.stdout:
            text += line
            if line.startswith("dying"):
                break
        host.send_signal(signal.SIGKILL)
        host.wait()
    else:
        text, errors = host.communicate(timeout=60)
        assert host.returncode == 0, text + errors
    limit = time.monotonic() + 10
    while games() and time.monotonic() < limit:
        time.sleep(0.05)
    assert not games(), "the game outlives its host"
    assert not blocks(host.pid), blocks(host.pid)
    lines = [line for line in text.splitlines() if line]
    x, y = {"1": (150, 90), "1.5": (100, 60), "2": (75, 45)}[scale] if mode == "window" else (100, 60)
    for wanted in [f"a {x} {y}", "up a", f"mouse1 {x} {y}", "up mouse1", "text hé", "wheel 1"]:
        assert wanted in lines, (wanted, text)
    assert "text hé" in lines[lines.index("kept"):lines.index("free")], "kept keys leave the letters to the game"
    assert "pause" not in lines, text
    assert ("draw resumed" in lines) == (mode == "window"), text
    assert not any("errors:" in line for line in lines), text
    if mode == "window" and renderer == game == "gl":
        same("alone.png", "tab.png")
    assert Image.open("tab.png").convert("RGB").getpixel((460, 240)) == (32, 48, 64)
    assert Image.open("changed.png").convert("RGB").getpixel((460, 240)) == (64, 144, 32)
    transfers = [line for line in lines if line.startswith("shared ")]
    want = os.environ.get("CASTREL_EXPECT_SHARED")
    if "software" in (renderer, game) or os.environ.get("CASTREL_SHARED_TEXTURES") == "0":
        want = "0"
    if want is not None:
        assert transfers == ["shared " + ("true" if want == "1" else "false")] * 3, text
        reads = next(int(line.split()[1]) for line in lines if line.startswith("readbacks "))
        assert (reads > 0) == (want == "0" and game == "gl"), text
    assert len(transfers) == 3, text
    print(renderer, game, mode, end, scale, ", ".join(transfers), "ok")


def alone(case):
    with tempfile.TemporaryDirectory() as folder:
        folder = Path(folder).resolve()
        (folder / "demo.rk").write_text(GAME)
        (folder / "host.rk").write_text(HOST)
        renderer, mode, end, scale, *options = case
        env = os.environ.copy()
        if "pixels" in options:
            env["CASTREL_SHARED_TEXTURES"] = "0"
        game = "software" if "mixed" in options else renderer
        return subprocess.run([sys.executable, Path(__file__).resolve(), rook, vm, renderer, mode, end, scale, game],
                              cwd=folder, env=env, capture_output=True, text=True)


if one:
    show(*one)
else:
    cases = [("gl", "window", "close", "1.5"), ("gl", "fit", "die", "1.5"), ("software", "fit", "close", "1.5"),
             ("gl", "window", "close", "1"), ("gl", "window", "close", "2"),
             ("gl", "window", "close", "1.5", "pixels"), ("gl", "fit", "close", "1.5", "mixed")]
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        results = list(pool.map(alone, cases))
    for done in results:
        print(done.stdout + done.stderr, end="")
    sys.exit(any(done.returncode for done in results))
