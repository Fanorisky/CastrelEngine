#!/usr/bin/env bash
# Run the same tests on a platform: tests/platforms.sh ROOK linux|windows|android|web
set -euo pipefail
rook=$(realpath "$1")
platform=$2
root=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'kill $(jobs -p) 2> /dev/null || true; rm -rf "$work"' EXIT
cp -r "$root/tests/platforms" "$work/game"
cp "$root/examples/moonkeep/assets/city.png" "$root/tests/cases/tone.ogg" \
    "$root/examples/workshop/assets/DejaVuSans.ttf" "$work/game/assets/"
echo "$platform" > "$work/game/assets/platform.txt"
: > "$work/game/assets/network.txt"
cd "$work"

# A server that nobody vouches for, and one that everybody knows.
peer() {
    openssl req -x509 -newkey rsa:2048 -nodes -keyout key.pem -out cert.pem -days 2 \
        -subj "/CN=$1" -addext "subjectAltName=IP:$1" 2> /dev/null
    openssl s_server -quiet -accept 8443 -key key.pem -cert cert.pem -www &
    printf 'https://%s:8443/ | Certificate verification failed\nhttps://github.com/ | status 200\n' "$1" \
        > game/assets/network.txt
}

case $platform in
    linux | windows) "$rook" test game ;;
    android)
        peer 10.0.2.2
        "$rook" test game --target android
        ;;
    web)
        "$rook" test game --target web -- --no-open --port 8790 &
        test=$!
        node "$root/web/open.mjs" 'http://127.0.0.1:8790/?test=0' &
        wait $test
        ;;
esac
