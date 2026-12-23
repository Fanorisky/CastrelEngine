#!/usr/bin/env python3
"""Verify Castrel's single-ABI APK, bytecode selection and native page alignment."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile
from zipfile import ZipFile

MACHINES = {"arm64-v8a": "AArch64", "armeabi-v7a": "ARM", "x86_64": "Advanced Micro Devices X86-64"}


def check(apk, abi, mode, ndk, sdk):
    tools = next((ndk / "toolchains/llvm/prebuilt").glob("*/bin/llvm-readelf"))
    zipalign = sdk / "build-tools/36.0.0/zipalign"
    if not zipalign.exists():
        zipalign = sdk / "build-tools/35.0.0/zipalign"
    subprocess.run([zipalign, "-c", "-P", "16", "4", apk], check=True)
    with ZipFile(apk) as archive, tempfile.TemporaryDirectory() as tmp:
        libraries = [name for name in archive.namelist() if name.startswith("lib/") and name.endswith(".so")]
        expected = {f"lib/{abi}/libSDL3.so", f"lib/{abi}/libmain.so"}
        if len(libraries) != len(expected) or set(libraries) != expected:
            raise ValueError(f"Unexpected packaged libraries for {abi}: {libraries}")
        if ("assets/castrel/game.rbc" in archive.namelist()) != (mode == "bytecode"):
            raise ValueError(f"Wrong bytecode asset selection for {mode}")
        for name in libraries:
            path = Path(tmp) / Path(name).name
            path.write_bytes(archive.read(name))
            headers = subprocess.check_output([tools, "-h", "-lW", path], text=True)
            machine = re.search(r"Machine:\s+(.+)", headers)
            if not machine or machine[1].strip() != MACHINES[abi]:
                raise ValueError(f"Wrong ELF architecture in {name}")
            loads = [int(line.split()[-1], 16) for line in headers.splitlines()
                     if line.lstrip().startswith("LOAD ")]
            # Android's 16 KB requirement applies to 64-bit ABIs.
            threshold = 4096 if abi == "armeabi-v7a" else 16384
            if not loads or min(loads) < threshold:
                raise ValueError(f"Bad ELF alignment in {name}: {loads}")
            print(f"{name} {machine[1].strip()} LOAD alignment {min(loads)}")
    print(f"{apk.name} {mode} {abi} APK alignment and library checks passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("apk", type=Path)
    parser.add_argument("abi", choices=MACHINES)
    parser.add_argument("mode", choices=("bytecode", "native"))
    args = parser.parse_args()
    check(args.apk, args.abi, args.mode, Path(os.environ["ANDROID_NDK_HOME"]),
          Path(os.environ["ANDROID_SDK_ROOT"]))
