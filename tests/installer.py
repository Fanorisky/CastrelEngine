#!/usr/bin/env python3
"""Check that the installers match those of Rook, then run Rook's tests with them."""
from pathlib import Path
import subprocess
import sys

rook, build = Path(sys.argv[1]), sys.argv[2]
tools = Path(__file__).resolve().parents[1] / "tools"
for name in ("install.sh", "install.ps1"):
    shared = [(folder / name).read_text().split("The lines below are the same", 1)[1]
              for folder in (tools, rook / "tools")]
    assert shared[0] == shared[1], f"copy the shared part of {rook / 'tools' / name}"
sys.exit(subprocess.run([sys.executable, rook / "tests/install.py", build, tools / "install",
                         "castrel"]).returncode)
