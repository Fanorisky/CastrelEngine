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

expect() {
    for _ in {1..30}; do
        if adb logcat -d | grep -F "$1"; then return; fi
        sleep 1
    done
    adb logcat -d | tail -n 200
    echo "error: expected $1" >&2
    return 1
}

check true
adb logcat -d | grep -F "OpenGL renderer:"
adb logcat -d | grep -F "device kernels: gpu=true"
adb shell settings put secure show_ime_with_hard_keyboard 1
adb shell input tap 300 100
expect "device keyboard: open"
adb shell input keyevent BACK
expect "device keyboard: closed"
# Hidden bars take no room, and those that a swipe brings back lie over the game for a moment.
adb shell input swipe 1000 2 1000 400 200
sleep 1
adb exec-out screencap -p > "${2:-$work}/bars.png"
sleep 6
adb logcat -d | grep -F "device room:"
adb logcat -d | grep -F "device room: 0 0 320 180"
[[ $(adb logcat -d | grep -cF "device room:") == 1 ]]
pid=$(adb shell pidof org.castrel.device)
adb logcat -c
adb shell input keyevent HOME
expect "device paused"
if adb logcat -d | grep -F "device resumed"; then exit 1; fi
adb shell am start -n org.castrel.device/org.libsdl.app.SDLActivity
expect "device resumed"
[[ $(adb shell pidof org.castrel.device) == "$pid" ]]
adb shell run-as org.castrel.device find files -name shot.png | grep shot.png
sed -i 's/"VIBRATE"//' "$work/device/rook.json"
check false
