#!/usr/bin/env bash
# Check the device helpers on a running Android emulator or phone.
set -euo pipefail
rook=$(realpath "$1")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cp -r "$(dirname "$0")/device" "$work/device"

check() {
    adb logcat -c
    "$rook" run "$work/device" --target android -- --no-logs
    for _ in {1..30}; do
        if adb logcat -d | grep -F "device ready: vibrate=$1"; then
            sleep 1
            adb shell pidof org.castrel.device
            return
        fi
        sleep 1
    done
    adb logcat -d | tail -n 200
    echo "error: expected vibrate=$1" >&2
    return 1
}

check true
adb shell run-as org.castrel.device find files -name shot.png | grep shot.png
sed -i 's/"VIBRATE"//' "$work/device/rook.json"
check false
