#!/usr/bin/env python3
"""Measure UI frame costs against an empty scene. Run with --help for the matrix."""
import argparse
import json
from pathlib import Path
import re
import statistics
import subprocess
import tempfile
import time

repo = Path(__file__).resolve().parents[1]
cases = ["empty", "20", "100", "500", "1000", "list", "editor", "hud", "menu", "curves", "scene"]


def measure(command, case, mode, scale, options):
    name, size = ("grid", case) if case.isdigit() else (case, "0")
    frames = options.frames + options.warmup
    start = time.monotonic()
    result = subprocess.run([*command, "--headless", "--renderer", options.renderer,
                             "--frames", str(frames), "--assets", repo / "examples/shared",
                             "--render-stats", "--", name, size, str(options.warmup), str(scale), mode],
                            capture_output=True, text=True, timeout=300)
    process_ms = (time.monotonic() - start) * 1000
    if result.returncode:
        raise RuntimeError(result.stderr + result.stdout)
    count, elapsed = map(int, result.stdout.split())
    stats = dict(re.findall(r"(\w+)=(\d+)", result.stderr))
    if count != options.frames or int(stats["frames"]) != frames:
        raise RuntimeError("incomplete run")
    return dict(ms=elapsed / count, process_ms=process_ms, draws=int(stats["draws"]) / frames,
                triangles=int(stats["triangles"]) / frames, uploads=int(stats["uploads"]),
                readbacks=int(stats["readbacks"]))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rook", type=Path)
    parser.add_argument("--renderer", choices=["gl", "software"], default="gl")
    parser.add_argument("--target", choices=["native", "vm"], default="native")
    parser.add_argument("--cases", nargs="+", choices=cases, default=cases)
    parser.add_argument("--modes", nargs="+", choices=["canvas", "layout", "full", "split", "cached",
                        "fractional", "auto", "adaptive", "analytic"], default=["canvas"])
    parser.add_argument("--scale", type=int, nargs="+", default=[1], help="3 for 1080p, 6 for 4K")
    parser.add_argument("--samples", type=int, default=5)
    parser.add_argument("--frames", type=int, default=180)
    parser.add_argument("--warmup", type=int, default=30)
    parser.add_argument("--out", type=Path, required=True)
    opts = parser.parse_args()
    if min(opts.frames, opts.samples, opts.warmup, *opts.scale) < 1:
        parser.error("use positive counts and scales")
    rook = opts.rook.resolve()
    with tempfile.TemporaryDirectory(prefix="castrel-ui-") as tmp:
        program = Path(tmp) / "ui.rbc"
        subprocess.run([rook, "build", repo / "benchmarks/ui.rk", "-o", program], check=True)
        command = [rook.with_name("castlevm"), program]
        if opts.target == "native":
            command = [Path(tmp) / "bench"]
            subprocess.run([rook, "build", program, "--native", "-o", *command], check=True)
        rows = []
        for scale in opts.scale:
            for case in opts.cases:
                trials = {mode: [] for mode in opts.modes}
                for i in range(opts.samples):
                    order = i % len(opts.modes)
                    for mode in opts.modes[order:] + opts.modes[:order]:
                        trials[mode].append(measure(command, case, mode, scale, opts))
                for mode, runs in trials.items():
                    ms = statistics.median(row["ms"] for row in runs)
                    print(f"{case:6} {scale}x {mode:10} {ms:8.3f} ms/frame", flush=True)
                    rows.append(dict(case=case, scale=scale, mode=mode, median_ms=ms, samples=runs))
                opts.out.write_text(json.dumps(dict(renderer=opts.renderer, target=opts.target,
                    frames=opts.frames, warmup=opts.warmup, results=rows), indent=2) + "\n")


if __name__ == "__main__":
    main()
