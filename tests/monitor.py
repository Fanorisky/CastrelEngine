import getpass
import json
import math
import os
from pathlib import Path
import subprocess
import sys
import tempfile

rook = sys.argv[1]
SOURCE = r'''
import env
import game
import strings
import game.debug as debug
import game.graphics as gfx
class Demo extends App {
    var kind: String = ""
    var sum: Float = 0
    var drawn: Int = 0
    var told: Bool = false
    var met: Bool = false
    // Some pictures come without a step, so nothing here waits for a certain one.
    override fn init() { _ = debug.frameTimes() }
    override fn update(dt: Float) {
        debug.measure("ai", fn() { if this.kind == "cpu" { for i in 0..3000000 { this.sum += sin(i * 0.001) } } })
        debug.count("enemies", 12)
        if this.drawn >= 10 && !this.met { this.met = true; debug.mark("boss") }
        if pressed("f3") { print("saw f3") }
        if pressed("mouse1") { print("saw click ${int(mouseX())}") }
        // Slow computers do several steps before a picture.
        if this.drawn >= 30 && !this.told {
            this.told = true
            let t = debug.frameTimes()
            print("limit ${t.limit} ${t.fps > 0} ${t.millis >= t.game}")
            assert(strings.contains(debug.report(), "limited by"), "report")
            assert(strings.contains(debug.device(), "renderer"), "device")
        }
    }
    override fn draw() {
        this.drawn += 1
        clear(0x203040)
        if this.kind == "wireframe" || this.kind == "overdraw" || this.kind == "batches" { _ = debug.view(this.kind) }
        if this.kind == "gpu" { for i in 0..60 { gfx.disk(320, 180, 700, gfx.Color(0xff0000 + i, 0.02)) } }
        for i in 0..20 { gfx.disk(300 + i * 8, 200, 20, gfx.Color(0xff8800)) }
        rect(500, 300, 20, 20, 0x00ff00)
    }
}
fn main() {
    let d = Demo()
    if env.args().length > 0 { d.kind = env.args()[0] }
    runWithConfig(d, GameConfig(640, 360, "Demo", 1))
}
'''


def check(condition, message):
    if not condition:
        raise SystemExit(message)


with tempfile.TemporaryDirectory() as folder:
    base = Path(folder)
    (base / "main.rk").write_text(SOURCE)

    def run(*args, frames=60, own=(), **env):
        values = {key: value for key, value in os.environ.items() if not key.startswith("CASTREL_")}
        result = subprocess.run(
            [rook, "run", "main.rk", "--renderer", "gl", "--frames", str(frames), *args, "--", *own],
            cwd=base, env=values | env, capture_output=True, text=True, timeout=120)
        check(result.returncode == 0, result.stdout + result.stderr)
        return result

    def report(kind="", **env):
        path = base / "report.json"
        path.unlink(missing_ok=True)
        result = run(own=[kind], CASTREL_DEBUG_REPORT="report.json", **env)
        text = path.read_text(encoding="utf-8")
        data = json.loads(text)
        millis = data["columns"].index("millis")
        for slow in data["slowFrames"]:
            check(data["frames"][slow["frame"]][millis] == slow["millis"], slow)
        return data, text + result.stderr

    data, text = report()
    check(data["summary"]["limitedBy"] == "NONE, ON TIME" or data["summary"]["millis"] > 17.8, data["summary"])
    width = len(data["columns"]) + len(data["measures"])
    check(len(data["frames"]) == data["summary"]["frames"] >= 55, "frames are missing")
    check(all(len(line) == width for line in data["frames"]), "a frame has other columns")
    check([m["name"] for m in data["measures"]] == ["ai", "enemies"], data["measures"])
    check(data["frames"][20][-1] == 12, "the count is missing")
    check([m["text"] for m in data["marks"]] == ["boss"], data["marks"])
    check(data["device"]["renderer"] == "OpenGL", data["device"])
    summary = data["summary"]
    frames = [dict(zip(data["columns"], line)) for line in data["frames"]]
    times = sorted(f["millis"] for f in frames)
    for rank in (50, 95, 99):
        check(summary[f"p{rank}"] == times[math.ceil(len(times) * rank / 100) - 1], summary)
    check(sum(f["overBudget"] for f in frames) == summary["overBudget"], summary)
    check(all(0 <= f["swapMillis"] <= f["wait"] for f in frames), frames[0])
    check(summary["maxSwapMillis"] == max(f["swapMillis"] for f in frames), summary)
    check(summary["previewReadbacks"] == summary["previewBytes"] == 0, summary)
    gpu = data["columns"].index("gpu")
    if "timing none" not in data["device"]["GPU limits"]:
        check(any(line[gpu] is not None for line in data["frames"]), "no times of the graphics card")
    secrets = [str(base), str(Path.home())]
    if len(getpass.getuser()) > 4:
        secrets.append(getpass.getuser())
    for secret in secrets:
        check(secret not in text, "a report names a person or a folder")

    data, _ = report(CASTREL_GPU_TIMES="none")
    check(data["summary"]["gpu"] is None and all(line[gpu] is None for line in data["frames"]),
          "times were made up for a driver without a timer")
    data, _ = report(CASTREL_GPU_TIMES="frames")
    check("timing" in data["device"]["GPU limits"], data["device"])
    data, _ = report("cpu")
    check(data["summary"]["limitedBy"] == "CPU, GAME CODE", data["summary"])
    data, _ = report("gpu")
    software = "llvmpipe" in data["device"].get("GPU", "")
    if software:
        check(data["summary"]["limitedBy"] == "PROBABLY GPU", data["summary"])
        check(any("CPU" in warning for warning in data["warnings"]), data["warnings"])
    data, _ = report(CASTREL_LOSE_CONTEXT="20")
    check(data["summary"]["frames"] >= 55, "losing the context ended the report")

    # The monitor takes its key and its clicks, and leaves no trace while it is closed.
    keys = base / "keys.input"
    keys.write_text("5 f3\n7\n40 mouse=30,30 mouse1\n42\n50 mouse=400,300 mouse1\n52\n")
    shown = run("--input", "keys.input", "--screenshot", "open.png", CASTREL_PANEL="1")
    check("saw f3" not in shown.stdout and "saw click 30" not in shown.stdout, shown.stdout)
    check("saw click 400" in shown.stdout, shown.stdout)
    plain = run("--input", "keys.input", "--screenshot", "plain.png", CASTREL_PANEL="0")
    check("saw f3" in plain.stdout and "saw click 30" in plain.stdout, plain.stdout)
    run("--screenshot", "closed.png", CASTREL_PANEL="1")
    pictures = {name: (base / f"{name}.png").read_bytes() for name in ("open", "plain", "closed")}
    check(pictures["plain"] == pictures["closed"], "a closed monitor changes the picture")
    check(pictures["plain"] != pictures["open"], "the monitor is not visible")
    for kind in ("wireframe", "overdraw", "batches"):
        run("--screenshot", f"{kind}.png", own=[kind])
        pictures[kind] = (base / f"{kind}.png").read_bytes()
    check(len(set(pictures.values())) == 5, "the views look the same")

    # A tap with four fingers opens it, but moving fingers do not.
    keys.write_text("5 touch0=20,20 touch1=40,60 touch2=60,90 touch3=90,99\n9\n")
    run("--input", "keys.input", "--screenshot", "tapped.png", CASTREL_PANEL="1")
    check((base / "tapped.png").read_bytes() != pictures["plain"], "four fingers do not open the monitor")
    keys.write_text("5 touch0=20,20 touch1=40,60 touch2=60,90 touch3=90,99\n7 touch0=90,20 touch1=40,60 touch2=60,90 touch3=90,99\n9\n")
    run("--input", "keys.input", "--screenshot", "moved.png", CASTREL_PANEL="1")
    check((base / "moved.png").read_bytes() == pictures["plain"], "moving fingers open the monitor")

    # A recording that starts at the panel.
    keys.write_text("5 f3\n7\n40 mouse=30,157 mouse1\n42\n")
    run("--input", "keys.input", frames=720, CASTREL_PANEL="1")
    files = list(base.glob("castrel-report-*.json"))
    check(len(files) == 1, "the button wrote no report")
    check(json.loads(files[0].read_text(encoding="utf-8"))["summary"]["frames"] > 100, "the recording is short")

    # A direct present loop with two collections and a growing heap in each frame.
    (base / "main.rk").write_text("""
fn main() {
    window(64, 48, "GC", 1)
    let kept: [String] = []
    while running() {
        collect()
        collect()
        for i in 0..20 { kept.push("frame ${frame()} item ${i}") }
        clear(0)
        present()
    }
    print(kept.length)
}
""")
    data, _ = report()
    summary = data["summary"]
    frames = [dict(zip(data["columns"], line)) for line in data["frames"]]
    check(len(frames) >= 55 and summary["gcFrames"] == len(frames), summary)
    check(all(f["collections"] == 2 and f["memoryCleaned"] and f["allocations"] >= 20 for f in frames),
          "collections or allocations missed")
    check(frames[-1]["heapObjects"] > frames[0]["heapObjects"], "the test should grow the heap")
    for key in ["allocations", "collections", "reclaimed", "gcMillis", "gcMarkMillis", "gcCleanupMillis", "gcSweepMillis"]:
        check(math.isclose(summary[key], sum(f[key] for f in frames)), (key, summary))
    check(summary["gcSweepMillis"] > 0, "no heap slices")
    check(summary["gcMillis"] > 0 and summary["gcOverBudget"] == summary["overBudget"], summary)
    check(summary["maxFrameGcMillis"] == max(f["gcMillis"] for f in frames), summary)
print("ok")
