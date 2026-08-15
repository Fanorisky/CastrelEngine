#!/usr/bin/env bash
# Check a finished Linux SDK archive on a clean system. Run it from outside a checkout.
# Usage: tools/check-linux-sdk.sh DIST [--native]
# --native also needs the development packages that SDK.md lists.
set -euo pipefail
dist=$(realpath "$1")
native=${2:-}
# Ubuntu 24.04 is the oldest supported system.
max_GLIBC=2.39 max_GLIBCXX=3.4.33 max_CXXABI=1.3.15
allowed='^(ld-linux-x86-64|libc|libm|libdl|libpthread|libgcc_s|libstdc\+\+|libGL|libpng16|libz|libfreetype|libsndfile)\.so'
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
fail() { echo "SDK check failed: $1" >&2; exit 1; }

(cd "$dist" && sha256sum --check ./*-SHA256SUMS.txt)
mkdir "$temp/moved sdk"
tar -xzf "$dist"/castrel-*-linux-*.tar.gz -C "$temp/moved sdk" --strip-components=1
sdk="$temp/moved sdk"

check_binary() {
    local file=$1 name symbols key highest limit
    symbols=$(objdump -T "$file")
    for key in GLIBC GLIBCXX CXXABI; do
        limit=max_$key
        highest=$(grep -oE "\b${key}_[0-9.]+" <<< "$symbols" | sed 's/.*_//' | sort -Vu | tail -1)
        [[ $(printf '%s\n' "$highest" "${!limit}" | sort -V | tail -1) == "${!limit}" ]] ||
            fail "$file needs ${key}_$highest, newer than ${!limit}"
        printf '%s_%s ' "$key" "${highest:-none}"
    done
    echo "${file#"$temp"/}"
    while read -r name; do
        [[ $name =~ $allowed ]] || fail "$file needs $name"
    done < <(readelf -d "$file" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p')
    # `rook bundle` lets a game find libraries in its own folder, and nowhere else.
    local own='^$'
    [[ $file != "$sdk"/games/* ]] || own='\[\$ORIGIN/lib\]$'
    ! readelf -d "$file" | grep -E '\((RPATH|RUNPATH)\)' | grep -vE "$own" ||
        fail "$file has a library path"
    ! ldd "$file" | grep 'not found' || fail "$file does not load"
}
count=0
while IFS= read -r -d '' file; do
    # Archives and scripts are not dynamic executables.
    readelf -h "$file" 2> /dev/null | grep -qE 'Type: +(DYN|EXEC)' || continue
    check_binary "$file"
    count=$((count + 1))
done < <(find "$sdk" -path "$sdk/share/castrel/android" -prune -o -type f ! -name '*.a' -print0)
[[ $count -ge 10 ]] || fail "only $count executables"

unset ROOK_HOME LD_LIBRARY_PATH
export PATH="$sdk/bin:$PATH" SDL_VIDEODRIVER=offscreen XDG_DATA_HOME="$temp/data" HOME="$temp"
cd "$temp"
rook --version
castlevm --version
rkslc --version

play() {
    local expected=$1
    shift
    local actual
    actual=$("$@")
    [[ $actual == "$expected" ]] || fail "$* printed: $actual"
}
runner=(--headless --frames 820 --input "$sdk/examples/runner/perfect.input")
clear='Runner clear'
rook build "$sdk/examples/runner" -o runner.rbc
play "$clear" castlevm runner.rbc "${runner[@]}" --assets "$sdk/examples/runner/assets" --screenshot vm.png
play "$clear" "$sdk/games/runner/runner" "${runner[@]}" --screenshot game.png
cmp vm.png game.png
play 'Platformer cleared' "$sdk/games/platformer/platformer" --headless --frames 550 \
    --input "$sdk/examples/platformer/perfect.input"
for game in towers form island; do
    "$sdk/games/$game/$game" --headless --frames 8 --screenshot "$game.png"
    test -s "$game.png"
done
"$sdk/games/island/island" --renderer gl --frames 8 --screenshot gl.png
test -s gl.png

for shader in "$sdk"/examples/shaders/assets/*.rksl; do rkslc "$shader"; done
rook run "$sdk/examples/shaders" --renderer gl --frames 8 --screenshot shaders.png
test -s shaders.png

rook new sample --game
rook test sample
rook run sample --headless --frames 4 --screenshot sample.png
rook search score --offline | grep -F 'scoreboard@1.0.0'
rook build sample --target web -o web
test -s web/index.html
# The Android toolchain is separate, so the tool must start and list what is missing.
rook doctor android > doctor.txt 2>&1 || true
grep -q '^ok *Castrel runtime' doctor.txt && grep -q '^MISSING *Android SDK' doctor.txt || fail "$(cat doctor.txt)"

if [[ $native == --native ]]; then
    rook build sample --native -o sample-native
    ./sample-native --headless --frames 4 --screenshot native.png
    cmp sample.png native.png
    check_binary "$temp/sample-native"
    rook bundle "$sdk/examples/runner" -o bundle
    play "$clear" bundle/runner "${runner[@]}"
    cmake -S "$sdk/examples/host" -B host -DCMAKE_PREFIX_PATH="$sdk"
    cmake --build host
    rook build "$sdk/examples/towers.rook" -o towers.rbc
    castlevm towers.rbc --headless --frames 8 --screenshot towers-vm.png
    host/render towers.rbc host.png
    cmp towers-vm.png host.png
fi
echo "SDK checks passed on $(. /etc/os-release && echo "$PRETTY_NAME")${native:+ with native builds}"
