#!/usr/bin/env python3
"""Exercise Workshop touch input and Activity transitions on a selected emulator."""

import argparse
from io import BytesIO
import os
from pathlib import Path
import subprocess
import time

from PIL import Image, ImageChops


PACKAGE = "org.castrel.workshop"
ACTIVITY = PACKAGE + "/org.libsdl.app.SDLActivity"
# Tab centers and accent colors from examples/workshop/src/main.rook.
PALETTES = (
    ("Polar", 64, (97, 228, 222)),
    ("Solar", 141, (255, 189, 112)),
    ("Iris", 218, (195, 160, 255)),
)


def point(image, x, y):
    # Workshop keeps its aspect ratio between black bars.
    zoom = min(image.width / 880, image.height / 520)
    left, top = (image.width - 880 * zoom) / 2, (image.height - 520 * zoom) / 2
    return round(left + x * zoom), round(top + y * zoom)


def visible(image, color):
    # Sample the button, title bar and footer. A launch preview or an opaque
    # system bar covering either edge must not pass as a working surface.
    samples = [(48, 415, color), (440, 10, (25, 27, 50)), (10, 510, (17, 19, 41))]
    return image.width > image.height and all(
        max(abs(a - b) for a, b in zip(image.getpixel(point(image, x, y)), rgb)) <= 10
        for x, y, rgb in samples
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--serial", default=os.environ.get("ANDROID_SERIAL"))
    parser.add_argument("--out", type=Path, required=True, help="screenshot and log directory")
    parser.add_argument("--cycles", type=int, default=3, help="pause/resume cycles")
    parser.add_argument("--timeout", type=int, default=60, help="seconds per transition")
    args = parser.parse_args()
    if not args.serial or args.cycles < 1 or args.timeout < 1:
        parser.error("set --serial or ANDROID_SERIAL and use positive cycles and timeout")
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
            time.sleep(0.4)
        raise RuntimeError(f"Timeout waiting for {label}. See {args.out}")

    def focus():
        current = shell("dumpsys window | grep mCurrentFocus | head -1")
        if "Application Not Responding" in current or "Application Error" in current:
            raise RuntimeError(current)
        if "ImmersiveModeConfirmation" in current:
            raise RuntimeError("Acknowledge Android's first full-screen prompt and rerun the test")
        return current

    if shell("getprop ro.kernel.qemu") != "1":
        parser.error("select an Android emulator for this test")
    focus()
    shell("am", "force-stop", PACKAGE)
    shell("am", "start", "-n", ACTIVITY)
    wait("Workshop focused", lambda: PACKAGE in focus())
    pid = shell("pidof", PACKAGE)
    if not pid.isdecimal():
        raise RuntimeError(f"Expected one Workshop process, found {pid!r}")

    def log():
        raw = adb("logcat", "-d", "--pid=" + pid, "-s", "SDL/APP:I").decode()
        lines = "\n".join(line for line in raw.splitlines() if "CastrelAndroid:" in line)
        (args.out / "workshop.log").write_text(lines + "\n", encoding="utf-8")
        if "fatal error" in lines:
            raise RuntimeError(lines)
        return lines

    def frame(label, palette):
        name, _, color = PALETTES[palette]
        previous = None

        def probe():
            nonlocal previous
            if PACKAGE not in focus():
                return False
            if shell("pidof", PACKAGE) != pid:
                raise RuntimeError("Workshop restarted during the test")
            data = adb("exec-out", "screencap", "-p")
            image = Image.open(BytesIO(data)).convert("RGB")
            if not visible(image, color):
                return False
            # Two different previews rule out a frozen frame cached by Android.
            preview = image.crop((*point(image, 400, 150), *point(image, 750, 390)))
            if previous is None or previous.size != preview.size:
                previous = preview
                return False
            if not ImageChops.difference(previous, preview).getbbox():
                return False
            (args.out / f"{label}-{name}.png").write_bytes(data)
            return image

        return wait(f"{label} {name} rendered and animating (PID {pid})", probe)

    def tap(image, index):
        palette = index % len(PALETTES)
        before = log()
        shell("input", "tap", *point(image, PALETTES[palette][1], 219))
        frame(f"tap-{index}", palette)
        after = log()
        for edge in ("touch DOWN", "touch UP"):
            if after.count(edge) <= before.count(edge):
                raise RuntimeError(f"Missing {edge} for tap {index}")
        return palette

    def transition(name, index, *intent):
        marker = "DID_ENTER_" + name
        count = log().count(marker)
        shell("am", "start", *intent)

        def finished():
            current = focus()
            focused = PACKAGE in current
            return (current and "null" not in current and focused == (name == "FOREGROUND")
                    and log().count(marker) > count)

        wait(f"{name.lower()} {index}", finished)

    try:
        image = frame("start", 0)
        if "OpenGL renderer:" not in log():
            raise RuntimeError("Workshop is not using OpenGL")
        for i in range(1, args.cycles + 1):
            palette = tap(image, i)
            transition("BACKGROUND", i, "-a", "android.intent.action.MAIN",
                       "-c", "android.intent.category.HOME")
            transition("FOREGROUND", i, "-n", ACTIVITY)
            image = frame(f"resume-{i}", palette)
        tap(image, args.cycles + 1)
    except Exception:
        (args.out / "failure.png").write_bytes(adb("exec-out", "screencap", "-p"))
        raise


if __name__ == "__main__":
    main()
