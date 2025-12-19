"""Validate static glTF 2.0 and GLB loading in software and OpenGL scenes."""
import base64
import io
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from PIL import Image

rook, vm = map(str, sys.argv[1:])
repo = Path(__file__).resolve().parents[1]


def run(*args, status=0):
    result = subprocess.run(list(map(str, args)), text=True, capture_output=True, timeout=240)
    if result.returncode != status:
        raise AssertionError(f"{args}\n{result.stdout}\n{result.stderr}")
    return result


def fixture(folder):
    folder.mkdir()
    texture = Image.new("RGBA", (4, 4))
    colors = ((235, 55, 65, 255), (245, 185, 65, 255),
              (70, 195, 150, 255), (60, 130, 225, 255))
    for y in range(4):
        for x in range(4):
            texture.putpixel((x, y), colors[(x // 2 + y // 2) % 4])
    image_bytes = io.BytesIO()
    texture.save(image_bytes, format="PNG")
    png = image_bytes.getvalue()

    positions = b"".join(struct.pack("<3f", *point) for point in
                         ((-.48, -.48, 0), (.48, -.48, 0), (.48, .48, 0), (-.48, .48, 0)))
    normals = b"".join(struct.pack("<3f", 0, 0, 1) for _ in range(4))
    uvs = b"".join(struct.pack("<2f", *point) for point in ((0, 0), (1, 0), (1, 1), (0, 1)))
    indices = struct.pack("<6H", 0, 1, 2, 0, 2, 3)
    geometry = positions + normals + uvs + indices
    views = [
        {"buffer": 0, "byteOffset": 0, "byteLength": len(positions), "target": 34962},
        {"buffer": 0, "byteOffset": len(positions), "byteLength": len(normals), "target": 34962},
        {"buffer": 0, "byteOffset": len(positions) + len(normals),
         "byteLength": len(uvs), "target": 34962},
        {"buffer": 0, "byteOffset": len(positions) + len(normals) + len(uvs),
         "byteLength": len(indices), "target": 34963},
        {"buffer": 0, "byteOffset": len(geometry), "byteLength": len(png)},
    ]
    accessors = [
        {"bufferView": 0, "componentType": 5126, "count": 4, "type": "VEC3",
         "min": [-.48, -.48, 0], "max": [.48, .48, 0]},
        {"bufferView": 1, "componentType": 5126, "count": 4, "type": "VEC3"},
        {"bufferView": 2, "componentType": 5126, "count": 4, "type": "VEC2"},
        {"bufferView": 3, "componentType": 5123, "count": 6, "type": "SCALAR"},
    ]
    doc = {
        "asset": {"version": "2.0", "generator": "Castrel Engine test"},
        "buffers": [{"uri": "data:application/octet-stream;base64," +
                     base64.b64encode(geometry).decode(), "byteLength": len(geometry)}],
        "bufferViews": views[:4], "accessors": accessors,
        "images": [{"uri": "pattern.png"}], "textures": [{"source": 0}],
        "materials": [{"pbrMetallicRoughness": {
            "baseColorFactor": [1, 1, 1, 1], "baseColorTexture": {"index": 0},
            "metallicFactor": .1, "roughnessFactor": .7}}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1,
                    "TEXCOORD_0": 2}, "indices": 3, "material": 0}]}],
        "nodes": [{"name": "parent", "translation": [0, 0, 3], "children": [1, 2]},
                  {"name": "left", "translation": [-.62, 0, 0], "mesh": 0},
                  {"name": "right", "translation": [.62, 0, 0], "mesh": 0}],
        "scenes": [{"nodes": [0]}], "scene": 0,
    }
    (folder / "pattern.png").write_bytes(png)
    doc_path = folder / "model.gltf"
    doc_path.write_text(json.dumps(doc), encoding="utf-8")

    blob = geometry + png
    doc["buffers"] = [{"byteLength": len(blob)}]
    doc["bufferViews"] = views
    doc["images"] = [{"bufferView": 4, "mimeType": "image/png"}]
    encoded = json.dumps(doc, separators=(",", ":")).encode()
    encoded += b" " * ((4 - len(encoded) % 4) % 4)
    binary = blob + b"\0" * ((4 - len(blob) % 4) % 4)
    total = 12 + 8 + len(encoded) + 8 + len(binary)
    glb = (struct.pack("<III", 0x46546C67, 2, total) +
           struct.pack("<II", len(encoded), 0x4E4F534A) + encoded +
           struct.pack("<II", len(binary), 0x004E4942) + binary)
    (folder / "model.glb").write_bytes(glb)


with tempfile.TemporaryDirectory(prefix="castrel-gltf-") as temp:
    work = Path(temp)
    assets = work / "assets"
    fixture(assets)
    base = (repo / "tests/cases/gltf.rook").read_text()
    # Keep relative paths anchored to the glTF file, including when the model lives in a subdirectory.
    nested = assets / "models"
    nested.mkdir()
    doc = json.loads((assets / "model.gltf").read_text())
    data = base64.b64decode(doc["buffers"][0]["uri"].split(",")[1])
    (nested / "mesh data.bin").write_bytes(data)
    doc["buffers"][0]["uri"] = "mesh%20data.bin"
    doc["images"][0]["uri"] = "../pattern.png"
    doc.pop("scene")
    (nested / "model.gltf").write_text(json.dumps(doc))
    reference = {}
    for extension in ("glb", "gltf", "nested"):
        source = work / f"gltf-{extension}.rook"
        name = "models/model.gltf" if extension == "nested" else f"model.{extension}"
        source.write_text(base.replace("model.glb", name), encoding="utf-8")
        rbc, binary = work / "scene.rbc", work / "scene"
        run(rook, "build", source, "-o", rbc)
        run(rook, "build", rbc, "--native", "-o", binary)
        for renderer in ("software", "gl"):
            expected = None
            for command in ((rook, "run", source), (vm, rbc), (binary, "--limit", 10000000), (binary,)):
                screenshot = work / f"{extension}-{renderer}.png"
                result = run(*command, "--headless", "--renderer", renderer,
                             "--frames", 1, "--screenshot", screenshot, "--assets", assets,
                             "--render-stats")
                assert result.stdout == "ok\n"
                image = Image.open(screenshot).convert("RGB")
                assert image.size == (128, 96)
                colors = image.crop((32, 18, 96, 80)).getcolors(maxcolors=20000)
                assert colors and len(colors) >= 3, colors
                assert sum(count for count, color in colors if color != (0, 0, 0)) > 1000, (extension, renderer, command, colors, result.stderr)
                if renderer == "gl":
                    assert "instances=2" in result.stderr and "draws=1 " in result.stderr
                    assert "uploads=3 " in result.stderr  # generated cube, one texture and one shared mesh
                pixels = screenshot.read_bytes()
                if expected is None:
                    expected = pixels
                assert pixels == expected == reference.setdefault(renderer, pixels), (extension, renderer, command)

    def reject(part, expected):
        invalid = work / "invalid.rook"
        invalid.write_text('fn main() { window(4,4,"",1); meshLoad("models/invalid.gltf") }')
        (nested / "invalid.gltf").write_text(json.dumps(part))
        error = run(rook, "run", invalid, "--headless", "--assets", assets, status=1).stderr
        assert expected in error, error

    (work / "outside.png").write_bytes((assets / "pattern.png").read_bytes())
    reject(dict(doc, images=[{"uri": "../../outside.png"}]), "unavailable in assets")
    reject(dict(doc, buffers=[{"uri": "mesh%20data.bin", "byteLength": len(data) + 1}]), "short glTF buffer")
    reject(dict(doc, extensionsRequired=["NOT_supported"]), "unsupported required glTF extension")
    reject(dict(doc, accessors=[dict(doc["accessors"][0], count=10000), *doc["accessors"][1:]]),
           "invalid glTF accessor")
    (nested / "mesh data.bin").write_bytes(data[:-2] + b"\xff\xff")
    reject(doc, "validation failed")
