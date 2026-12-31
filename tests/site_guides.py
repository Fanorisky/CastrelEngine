"""Execute every Rook example in the website guides. VitePress checks their links."""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

repo = Path(__file__).resolve().parents[1]
rook = Path(sys.argv[1]).resolve()
only = set(sys.argv[2:])
fence = re.compile(r"^```rook[ \t]*\n(.*?)^```[ \t]*$", re.M | re.S)


def execute(job):
    page, line, code, folder = job
    home = folder / f"{page.stem}-{line}"
    home.mkdir()
    source = home / "main.rk"
    # Saves on Windows ignore XDG_DATA_HOME, so keep them apart from real games.
    code = re.sub(r'\b(SaveData|Preferences|directory)\("', rf'\1("guide-test-{page.stem}-{line}-', code)
    source.write_text(code, encoding="utf-8")
    commands = []
    if re.search(r"^fn main\(", code, re.M):
        commands.append(["run", source, "--headless", "--frames", "3"])
    if re.search(r'^test "', code, re.M):
        commands.append(["test", source])
    if not commands:
        return f"{page.name}:{line} needs a runnable main or test"
    for args in commands:
        result = subprocess.run([rook, *args, "--limit", "20000000", "--assets", folder / "assets"],
                                capture_output=True, text=True, timeout=60,
                                env=dict(os.environ, XDG_DATA_HOME=str(home)))
        if result.returncode:
            return f"{page.name}:{line}\n{result.stdout}{result.stderr}"


with tempfile.TemporaryDirectory(prefix="castrel guides ") as tmp:
    folder = Path(tmp)
    (folder / "assets").mkdir()
    for asset in [*repo.glob("examples/*/assets/*"), *repo.glob("examples/shared/*")]:
        (folder / "assets" / asset.name).write_bytes(asset.read_bytes())
    jobs = []
    for page in sorted((repo / "website/guide").glob("*.md")):
        if only and page.stem not in only:
            continue
        text = page.read_text(encoding="utf-8")
        named = re.findall(r"^```rksl\n// (\S+)\n(.*?)^```$", text, re.M | re.S)
        named += re.findall(r"^```json \[(\S+)\]\n(.*?)^```$", text, re.M | re.S)
        for name, code in named:
            path = folder / "assets" / name
            path.parent.mkdir(exist_ok=True)
            path.write_text(code)
        jobs += [(page, text[:block.start()].count("\n") + 2, block[1], folder)
                 for block in fence.finditer(text)]
    if not jobs:
        raise SystemExit("no Rook code blocks found")
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        errors = [error for error in pool.map(execute, jobs) if error]
if errors:
    raise SystemExit("\n".join(errors))
print(f"Executed {len(jobs)} guide examples")
