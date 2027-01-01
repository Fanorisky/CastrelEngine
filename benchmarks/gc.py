#!/usr/bin/env python3
"""Compare replacing objects and reusing slots with the regular JIT."""
import argparse
import json
import math
import os
from pathlib import Path
import statistics
import subprocess
import tempfile


def measure(vm, program, live, mode, budget, opts, folder):
    path = folder / "report.json"
    path.unlink(missing_ok=True)
    args = [vm, program, "--renderer", opts.renderer, "--frames", str(opts.frames + opts.warmup)]
    if not opts.paced:
        args.append("--headless")
    args += ["--", str(live), str(opts.objects), mode, "on" if opts.vsync else "off", str(budget)]
    result = subprocess.run(args, cwd=folder, env=dict(os.environ, CASTREL_DEBUG_REPORT=path.name),
                            text=True, capture_output=True, timeout=900)
    if result.returncode or not path.exists():
        raise RuntimeError(result.stdout + result.stderr)
    report = json.loads(path.read_text(encoding="utf-8"))
    # The monitor uses the first present as the starting timestamp.
    rows = report["frames"][opts.warmup - 1:]
    if len(rows) != opts.frames:
        raise RuntimeError(f"expected {opts.frames} frames, got {len(rows)}")

    def column(key):
        index = report["columns"].index(key)
        return [row[index] for row in rows]

    frames = sorted(column("millis"))
    pauses = [ms for count, ms in zip(column("collections"), column("gcMillis")) if count]
    return dict(live=live, mode=mode, budget_us=budget, result=result.stdout.strip(),
                allocations=sum(column("allocations")), collections=sum(column("collections")),
                gc_frames=len(pauses), median_gc_frame_ms=statistics.median(pauses) if pauses else 0,
                max_gc_frame_ms=max(pauses, default=0), sweep_ms=sum(column("gcSweepMillis")),
                p99_ms=frames[math.ceil(0.99 * len(frames)) - 1], max_ms=frames[-1],
                over_budget=sum(column("overBudget")) if opts.paced else None)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rook", type=Path)
    parser.add_argument("--live", type=int, nargs="+", default=[50000, 750000])
    parser.add_argument("--objects", type=int, default=20000)
    parser.add_argument("--frames", type=int, default=1200)
    parser.add_argument("--warmup", type=int, default=30)
    parser.add_argument("--samples", type=int, default=3)
    parser.add_argument("--renderer", choices=["software", "gl"], default="software")
    parser.add_argument("--paced", action="store_true", help="open the window and cap at 60 FPS")
    parser.add_argument("--vsync", action="store_true", help="request VSync in a paced run")
    parser.add_argument("--out", type=Path, required=True)
    opts = parser.parse_args()
    if min(opts.live) < 0 or min(opts.objects, opts.warmup, opts.frames, opts.samples) < 1:
        parser.error("use positive counts, except --live which can also be zero")
    if opts.frames + opts.warmup > 36001:
        parser.error("the monitor can record at most 36,000 intervals")
    if opts.vsync and not opts.paced:
        parser.error("--vsync needs --paced")
    rook = opts.rook.resolve()
    vm = rook.with_name("castlevm" + rook.suffix)
    results = []
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        program = folder / "gc.rbc"
        subprocess.run([rook, "build", Path(__file__).with_suffix(".rk"), "-o", program], check=True)
        variants = [("replace", 0), ("replace", 250), ("reuse", 250)]
        for live in opts.live:
            for trial in range(opts.samples):
                offset = trial % len(variants)
                expected = None
                for mode, budget in variants[offset:] + variants[:offset]:
                    row = measure(vm, program, live, mode, budget, opts, folder)
                    if not opts.paced and expected and expected != row["result"]:
                        raise RuntimeError("the fixed-step checksums differ")
                    expected = row["result"]
                    results.append(dict(trial=trial + 1, **row))
                    print(live, mode, f"{budget} us", row["collections"], "collections,",
                          f'P99 {row["p99_ms"]:.2f} ms', flush=True)
    opts.out.write_text(json.dumps(dict(frames=opts.frames, warmup=opts.warmup, paced=opts.paced,
                                        vsync=opts.vsync, renderer=opts.renderer, objects=opts.objects,
                                        results=results), indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
