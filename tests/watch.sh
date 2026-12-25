#!/usr/bin/env bash
# Change a game that runs on an Android emulator or phone.
set -euo pipefail
rook=$(realpath "$1")
root=$(realpath "$(dirname "$0")")
work=$(mktemp -d)
cp -r "$root/watch" "$work/watch"
adb logcat -c
"$rook" run "$work/watch" --target android --watch > "$work/log" 2>&1 &
job=$!
trap 'kill $job 2> /dev/null || true; rm -rf "$work"' EXIT

expect() {
    for _ in {1..60}; do
        if grep -aF "$1" "$work/log"; then return; fi
        sleep 1
    done
    cat "$work/log"
    echo "error: expected $1" >&2
    return 1
}

expect "watch: first"
pid=$(adb shell pidof org.castrel.watch)
sed -i 's/"first"/"second"/' "$work/watch/src/main.rook"
expect "watch: second"
# The counter goes on, so the game kept its state.
before=$(grep -aoE "first [0-9]+" "$work/log" | tail -1 | cut -d' ' -f2)
after=$(grep -aoE "second [0-9]+" "$work/log" | head -1 | cut -d' ' -f2)
((after == before + 30))
cp "$root/../examples/moonkeep/assets/city.png" "$work/watch/assets/sky.png"
expect "reloaded sky.png"
sed -i 's/ticks += 1/ticks += oops/' "$work/watch/src/main.rook"
expect "keeping current code"
[[ $(adb shell pidof org.castrel.watch) == "$pid" ]]
adb shell am force-stop org.castrel.watch
wait $job
