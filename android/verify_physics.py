#!/usr/bin/env python3
"""Check Pinfall's static plugins, touch scoring and Activity resume on one emulator."""
import argparse
from io import BytesIO
import os
from pathlib import Path
import subprocess
import time
from PIL import Image, ImageChops

PACKAGE = "org.castrel.physics"
ACTIVITY = PACKAGE + "/org.libsdl.app.SDLActivity"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--serial", default=os.environ.get("ANDROID_SERIAL"))
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--mode", choices=("native", "bytecode"), required=True)
    parser.add_argument("--timeout", type=int, default=120)
    args = parser.parse_args()
    if not args.serial or args.timeout < 1:
        parser.error("select an emulator and positive timeout")
    args.out.mkdir(parents=True, exist_ok=True)
    command = ["adb", "-P", os.environ.get("ANDROID_ADB_SERVER_PORT", "5037"), "-s", args.serial]

    def adb(*params):
        return subprocess.check_output([*command, *map(str, params)], timeout=args.timeout)

    def shell(*params):
        return adb("shell", *params).decode().strip()

    def wait(label, probe):
        deadline = time.monotonic() + args.timeout
        while time.monotonic() < deadline:
            result = probe()
            if result:
                print(label, flush=True)
                return result
            time.sleep(0.5)
        raise RuntimeError("Timeout waiting for " + label)

    def focused():
        return PACKAGE in shell("dumpsys window | grep mCurrentFocus | head -1")

    if shell("getprop ro.kernel.qemu") != "1":
        parser.error("select the emulator for this test")
    print(args.mode, "API", shell("getprop ro.build.version.sdk"), shell("getprop ro.product.cpu.abi"),
          "page size", shell("getconf PAGE_SIZE"), flush=True)
    shell("am", "force-stop", PACKAGE)
    shell("am", "start", "-n", ACTIVITY)
    wait("Pinfall focused", focused)
    pid = shell("pidof", PACKAGE)
    if not pid.isdecimal():
        raise RuntimeError("Expected one game process")

    def log():
        raw = adb("logcat", "-d", "--pid=" + pid, "-s", "SDL/APP:I").decode()
        lines = "\n".join(line for line in raw.splitlines() if "CastrelAndroid:" in line)
        (args.out / "game.log").write_text(lines + "\n", encoding="utf-8")
        if "fatal error" in lines or "finished" in lines:
            raise RuntimeError(lines)
        return lines

    def position(img, x, y):
        # The canvas keeps its shape between black bars.
        scale = min(img.width / 480, img.height / 270)
        return (round((img.width - 480 * scale) / 2 + x * scale),
                round((img.height - 270 * scale) / 2 + y * scale))

    def score(img):
        # Keep only the light score glyphs. The panel underneath changes
        # colour for 48 ticks after every landing.
        panel = img.crop((*position(img, 360, 82), *position(img, 460, 109)))
        digits = panel.convert("L").point(lambda value: 255 if value >= 180 else 0)
        if not digits.getbbox():
            raise RuntimeError("Missing score")
        return digits

    def frame(label, count):
        def probe():
            if not focused():
                return False
            if shell("pidof", PACKAGE) != pid:
                raise RuntimeError("Pinfall restarted unexpectedly")
            png = adb("exec-out", "screencap", "-p")
            img = Image.open(BytesIO(png)).convert("RGB")
            if img.width <= img.height:
                return False
            def color(x, y):
                return img.getpixel(position(img, x, y))
            def near(pixel, expected):
                return max(abs(a-b) for a, b in zip(pixel, expected)) <= 12
            # The first coin lands in the central 100-point slot. Additional
            # scored balls have colored centres instead of empty blue slots.
            if not near(color(361, 220), (255, 203, 84)) or not near(color(367, 154), (255, 203, 84)):
                return False
            if any(max(color(367 + 22 * i, 154)) < 160 for i in range(count)):
                return False
            if max(color(367 + count * 22, 154)) >= 160:
                return False
            (args.out / (label + ".png")).write_bytes(png)
            return img
        return wait(f"{label} with {count} landings", probe)

    def tap(img, count):
        before = log()
        shell("input", "tap", *position(img, 276, 55))
        after = frame(f"drop-{count}", count)
        lines = log()
        if any(lines.count(edge) <= before.count(edge) for edge in ("touch DOWN", "touch UP")):
            raise RuntimeError("Missing SDL touch edges")
        if not ImageChops.difference(score(img), score(after)).getbbox():
            raise RuntimeError("SQLite-backed score did not change")
        return after

    try:
        first = frame("start", 1)
        mode = "native C11" if args.mode == "native" else "bytecode"
        if "launching Rook " + mode not in log():
            raise RuntimeError("Unexpected backend")
        second = tap(first, 2)
        shell("am", "start", "-a", "android.intent.action.MAIN", "-c", "android.intent.category.HOME")
        wait("background", lambda: not focused() and "DID_ENTER_BACKGROUND" in log())
        shell("am", "start", "-n", ACTIVITY)
        wait("foreground", lambda: focused() and "DID_ENTER_FOREGROUND" in log())
        resumed = frame("resume", 2)
        if ImageChops.difference(score(second), score(resumed)).getbbox():
            raise RuntimeError("Score changed while suspended")
        tap(resumed, 3)
        print("Pinfall", mode, "passed on PID", pid)
    except Exception:
        if focused():
            (args.out / "failure.png").write_bytes(adb("exec-out", "screencap", "-p"))
        raise


if __name__ == "__main__":
    main()
