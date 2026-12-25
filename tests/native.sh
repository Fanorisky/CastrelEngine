#!/usr/bin/env bash
# Check games compiled with the NDK, and games with plugins, on a running Android emulator.
set -euo pipefail
rook=$(realpath "$1")
root=$(realpath "$(dirname "$0")/..")
out=${2:-check}

expect() {
    for _ in {1..40}; do
        if adb logcat -d | grep -F "$1"; then return; fi
        sleep 1
    done
    adb logcat -d | tail -n 200
    echo "error: expected $1" >&2
    return 1
}

for mode in "" --native; do
    adb logcat -c
    "$rook" run "$root/tests/native" --target android $mode -- --no-logs
    expect "native test: 2178309 in"
    expect "index 7 out of bounds"
    expect "at take ("
    adb shell am force-stop org.castrel.nativetest

    "$rook" run "$root/examples/physics" --target android --trust-plugins $mode -- --no-logs
    name=${mode:---bytecode}
    python3 "$root/android/verify_physics.py" --out "$out/physics-${name#--}" --mode "${name#--}"
    adb shell am force-stop org.castrel.physics
done
adb logcat -c
"$rook" run "$root/examples/moonkeep" --target android --native -- --no-logs
expect "launching Rook native C11"
sleep 5
adb exec-out screencap -p > "$out/moonkeep-native.png"
adb shell pidof org.castrel.moonkeep
if adb logcat -d | grep "fatal error\|runtime error: "; then exit 1; fi
