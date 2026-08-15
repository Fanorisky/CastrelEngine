"""Test the web platform tool with a stand-in for the browser runtime."""
import http.client
import json
import os
from pathlib import Path
import signal
import socket
import struct
import subprocess
import sys
import tempfile

from PIL import Image

tool = Path(sys.argv[1])
PNG = b"\x89PNG\r\n\x1a\nicon"


def unpack(path):
    data = path.read_bytes()
    assert data[:4] == b"CSTL"
    offset = 8 + struct.unpack("<I", data[4:8])[0]
    files = {}
    for name, size, _ in json.loads(data[8:offset]):
        files[name] = data[offset:offset + size]
        offset += size
    assert offset == len(data)
    return files


def free_port():
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


def main(root):
    repo = Path(__file__).resolve().parents[1]
    version = next(line.split()[2] for line in (repo / "CMakeLists.txt").read_text().splitlines()
                   if line.startswith("project(CastrelEngine"))
    runtime = root / "runtime"
    (runtime / "licenses").mkdir(parents=True)
    (runtime / "index.html").write_text("<head><title>Castrel</title></head>")
    (runtime / "index.wasm").write_bytes(b"\0asm")
    (runtime / "licenses/SDL3.txt").write_text("notice")
    (runtime / "runtime.json").write_text(json.dumps({"castrel": version}))
    game = root / "game folder"
    (game / "assets/art").mkdir(parents=True)
    (game / "assets/art/hero é.png").write_bytes(bytes(range(256)))
    (game / "assets/empty").write_bytes(b"")
    (game / "assets/link").symlink_to(root)
    shader = game / "assets/look.rksl"
    (game / "assets/lib").mkdir()
    module = game / "assets/lib/tone.rksl"
    module.write_text("module tone { fn keep(c: Vec4) -> Vec4 { return c } }")
    source = "import \"lib/tone.rksl\"; shader Look { fragment fn main(input: SpriteInput) -> Vec4 { return tone.keep(input.color) } }"
    shader.write_text(source)
    (game / "icon.png").write_bytes(PNG)
    env = os.environ | {"CASTREL_WEB_RUNTIME": str(runtime), "CASTREL_ASSET_CACHE": str(root / "cache")}

    def command(name, config=None, args=(), **project):
        stage = Path(tempfile.mkdtemp(dir=root))
        (stage / "game.rbc").write_text("bytecode")
        (stage / "project.json").write_text(json.dumps({
            "format": 1, "rook": "0.2.1", "name": "demo", "version": "", "root": str(game),
            "assets": str(game / "assets"), "output": "", "release": False, "plugins": [],
            "config": config or {}} | project))
        return [tool, name] + ([] if name == "doctor" else [stage, *args])

    def tests(names, answers, code):
        port = str(free_port())
        server = subprocess.Popen(
            command("run", args=["--no-open", "--port", port],
                    tests=[{"name": n, "function": 7 + i} for i, n in enumerate(names)]),
            env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        try:
            assert f"Testing at http://127.0.0.1:{port}/?test=0" in server.stdout.readline()
            for path, body, reply in answers:
                connection = http.client.HTTPConnection("127.0.0.1", int(port), timeout=10)
                connection.request("POST", path, body.encode())
                assert connection.getresponse().read().decode() == reply, path
            assert server.wait(20) == code
            return server.stdout.read()
        finally:
            server.kill()
            server.wait()

    def run(name, config=None, code=0, **options):
        result = subprocess.run(command(name, config, **options), capture_output=True, text=True,
                                env=env, timeout=60)
        assert result.returncode == code, (result.returncode, result.stdout, result.stderr)
        return result.stdout + result.stderr

    assert "Ready to build" in run("doctor")
    (runtime / "runtime.json").write_text('{"castrel": "0.1.0"}')
    assert "it is for Castrel 0.1.0" in run("doctor", code=1)
    assert "it is for Castrel 0.1.0" in run("build", code=1)
    (runtime / "runtime.json").unlink()
    assert "tools/web-runtime.sh" in run("build", code=1)
    (runtime / "runtime.json").write_text(json.dumps({"castrel": version}))

    out = game / "out/web"
    assert run("build", {"title": "Tom & <Jerry>", "icon": "icon.png"}).strip() == str(out)
    sizes = json.loads((out / "index.html").read_text().split("castrelSizes = ")[1].split("</script>")[0])
    assert sizes == {name: (out / name).stat().st_size for name in ("index.wasm", "game.data")}
    files = unpack(out / "game.data")
    look = json.loads(files.pop("assets/look.rksl"))
    assert look["name"] == "Look" and list(look["modules"]) == ["assets/lib/tone.rksl"]
    assert files.pop("assets/lib/tone.rksl") == module.read_bytes()
    # Only a release converts assets.
    sound = game / "assets/beep.wav"
    sound.write_bytes(struct.pack("<4sI4s4sIHHIIHH4sI", b"RIFF", 20036, b"WAVE", b"fmt ", 16, 1, 1, 22050, 44100,
                           2, 16, b"data", 20000) + bytes(20000))
    packing = {"packing": {"ogg": True}, "unused": ["beep.wav"]}
    run("build", output=str(root / "debug"), **packing)
    assert unpack(root / "debug/game.data")["assets/beep.wav"] == sound.read_bytes()
    report = run("build", output=str(root / "release"), release=True, **packing)
    assert "Largest files" in report and "Not named in the code" in report, report
    assert unpack(root / "release/game.data")["assets/beep.wav"].startswith(b"OggS")
    picture = game / "assets/art/ground.png"
    Image.new("RGB", (32, 32), (90, 140, 60)).save(picture)
    run("build", output=str(root / "phone"), release=True, packing={"compress": ["art/"], "keep": []})
    ground = unpack(root / "phone/game.data")["assets/art/ground.png"]
    assert ground[:4] == b"CTEX" and ground[5] == 1, ground[:16]  # ETC2, the format of phones
    picture.unlink()
    sound.unlink()
    shader.write_text(source.replace("input.color", "input.uv"))
    assert "assets/look.rksl:1:109: 'c' needs Vec4, not Vec2" in run("build", code=1)
    shader.unlink()
    module.unlink()
    assert files == {
        "game.rbc": b"bytecode", "assets/art/hero é.png": bytes(range(256)), "assets/empty": b""}
    page = (out / "index.html").read_text()
    assert "<title>Tom &amp; &lt;Jerry></title>" in page and 'href="icon.png"' in page
    assert (out / "icon.png").read_bytes() == PNG
    assert (out / "licenses/SDL3.txt").read_text() == "notice"
    assert not (out / "runtime.json").exists()

    # A rebuild replaces its own files and keeps the others.
    (out / "CNAME").write_text("example.com")
    (game / "assets/empty").unlink()
    run("build")
    assert "assets/empty" not in unpack(out / "game.data")
    assert "<title>demo</title>" in (out / "index.html").read_text()
    assert (out / "CNAME").exists() and not (out / "icon.png").exists()

    printed = tests(["one", "two"], [("/castrel-test?test=1", "", ""), ("/castrel-test?test=0", "", "1"),
                                     ("/castrel-test?test=1", "broken é", "")], 1)
    assert "PASS one" in printed and "FAIL two\nbroken é" in printed and "1 passed, 1 failed" in printed
    assert "1 passed, 0 failed" in tests(["one"], [("/castrel-test?test=0", "", "")], 0)

    (root / "other").mkdir()
    (root / "other/notes.txt").write_text("mine")
    assert "new directory" in run("build", code=1, output=str(root / "other"))
    assert "new directory" in run("build", code=1, output=str(root / "other/notes.txt"))
    for config, message in (({"name": "x"}, "unknown field"), ({"title": 1}, "non-empty string"),
                            ({"icon": "../runtime/index.html"}, "PNG file inside")):
        assert message in run("build", config, code=1), message
    assert "web/build.sh" in run("build", code=1, plugins=["frame"])
    assert "unexpected web option" in run("build", code=1, args=["--port", "8000"])
    assert "1 to 65535" in run("run", code=1, args=["--port", "70000"])

    with socket.socket() as taken:
        taken.bind(("127.0.0.1", 0))
        taken.listen()
        port = str(taken.getsockname()[1])
        assert "is in use" in run("run", code=1, args=["--no-open", "--port", port])
    server = subprocess.Popen(command("run", args=["--no-open", "--port", port]), env=env,
                              stdout=subprocess.PIPE, text=True)
    try:
        while "Press Ctrl+C" not in (line := server.stdout.readline()):
            assert line, "the server stopped"
        silent = socket.create_connection(("127.0.0.1", int(port)))

        def get(path, method="GET"):
            connection = http.client.HTTPConnection("127.0.0.1", int(port), timeout=10)
            connection.request(method, path)
            response = connection.getresponse()
            return response.status, response.getheader("Content-Type"), response.read()

        assert get("/?x=1")[:2] == (200, "text/html; charset=utf-8")
        # The debug panel is for this server only, not for the files.
        assert b"castrelRun = true" in get("/")[2]
        assert "castrelRun" not in (out / "index.html").read_text()
        assert get("/index.wasm") == (200, "application/wasm", b"\0asm")
        assert get("/game.data")[2] == (out / "game.data").read_bytes()
        assert get("/index.wasm", "HEAD") == (200, "application/wasm", b"")
        assert get("/../../icon.png")[0] == 404
        assert get("/", "POST")[0] == 405
        silent.close()
        server.send_signal(signal.SIGINT)
        assert server.wait(10) == 0
    finally:
        server.kill()
        server.wait()


with tempfile.TemporaryDirectory(prefix="castrel-web-") as folder:
    main(Path(folder).resolve())
