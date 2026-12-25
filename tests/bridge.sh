#!/usr/bin/env bash
# Check Java and Kotlin bridges on a running Android emulator in landscape with 1080 lines.
set -euo pipefail
rook=$(realpath "$1")
root=$(dirname "$0")

expect() {
    for _ in {1..40}; do
        if adb logcat -d | grep -F "$1"; then return; fi
        sleep 1
    done
    adb logcat -d | tail -n 200
    echo "error: expected $1" >&2
    return 1
}

adb logcat -c
"$rook" run "$root/../examples/bridge" --target android -- --no-logs
expect "bridge: echo São 🎮"
pid=$(adb shell pidof org.castrel.bridge)
# The canvas is six times larger and centered.
left=$((($(adb shell wm size | grep -oE '[0-9]+$') - 1920) / 2))
adb shell pm grant org.castrel.bridge android.permission.POST_NOTIFICATIONS
adb shell input tap $((left + 235 * 6)) $((44 * 6))
expect "bridge: notified"
adb shell dumpsys notification --noredact | grep -F "Your energy is full"
adb shell input tap $((left + 85 * 6)) $((44 * 6))
sleep 3
adb shell input keyevent BACK
expect "bridge: paused"
expect "bridge: share closed"
[[ $(adb shell pidof org.castrel.bridge) == "$pid" ]]

adb logcat -c
"$rook" run "$root/bridge" --target android -- --no-logs
expect "bridge test: all messages"
