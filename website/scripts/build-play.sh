#!/usr/bin/env bash
# Rebuilds public/play. Usage: website/scripts/build-play.sh [engine checkout]
# Needs an active Emscripten SDK and ROOK_BIN, as described in web/README.md.
set -euo pipefail
site="$(cd "$(dirname "$0")/.." && pwd)"
engine="$(cd "${1:-$site/..}" && pwd)"
out="$site/public/play"
work="${BUILD_DIR:-/tmp/castrel-play-build}"
: "${ROOK_BIN:?Set ROOK_BIN to a Castrel rook executable}"
mkdir -p "$work/packs"

BUILD_DIR="$work/web" "$engine/web/build.sh" examples/chess
for file in js wasm compat.js compat.wasm; do
    install -m 644 "$work/web/dist/index.$file" "$out/runtime.$file"
done

# The playground compiles with the same engine that runs the result.
emcmake cmake -S "$site/playground" -B "$work/compiler" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
    "-DCASTREL_ROOT=$engine"
cmake --build "$work/compiler" --target compiler -j "$(nproc)"
for file in js wasm; do
    install -m 644 "$work/compiler/compiler.$file" "$out/compiler.$file"
done

pack() {
    local id=$1 title=$2 source=$3
    shift 3
    local dir="$work/packs/$id"
    rm -rf "$dir"
    mkdir -p "$dir/assets"
    # A bundle keeps the checkout paths out of the public bytecode.
    "$ROOK_BIN" bundle "$source" --bytecode --loose -o "$dir/bundle"
    mv "$dir/bundle/game.rbc" "$dir/game.rbc"
    rm -r "$dir/bundle"
    if (( $# )); then cp -R "$@" "$dir/assets/"; fi
    printf '%s' "$title" > "$dir/title"
    node "$engine/web/pack.mjs" "$dir/game.rbc" "$dir/assets" "$out/$id.data"
}
games="$engine/examples"
pack lentera "Lentera" "$games/lentera" "$games/lentera/assets/."
pack mercusuar "Mercusuar" "$games/mercusuar" "$games/mercusuar/assets/."
pack gust "Gust" "$games/gust" "$games/gust/assets/."
pack chess "Chess" "$games/chess" "$games/chess/assets/."
pack swarm "Swarm" "$games/swarm" "$games/swarm/assets/."
# The shared files come first, as guide/assets.md says. Other names must mean one picture.
borrow() {
    local found
    if [[ -f "$games/shared/$1" ]]; then
        echo "$games/shared/$1"
        return
    fi
    found=$(find "$games" -path "*/assets/$1" | sort)
    if [[ -z "$found" || $(xargs -d '\n' sha256sum <<< "$found" | cut -d' ' -f1 | sort -u | wc -l) != 1 ]]; then
        echo "No single file is called $1: $found" >&2
        return 1
    fi
    head -1 <<< "$found"
}
for source in "$site"/samples/*.rk; do
    id=$(basename "$source" .rk)
    assets=()
    # Samples borrow the asset files of the example games.
    for name in $(grep -oE '"[A-Za-z0-9_-]+\.(png|wav|ttf|glb|hdr)"' "$source" | tr -d '"' | sort -u); do
        # Separate, so that a failure stops the script.
        file=$(borrow "$name")
        assets+=("$file")
        if [[ "$name" == *.ttf ]]; then assets+=("$games/shared/DejaVu-LICENSE.txt"); fi
    done
    if [[ -f "$site/samples/$id.rksl" ]]; then assets+=("$site/samples/$id.rksl"); fi
    pack "$id" "$id" "$source" "${assets[@]}"
done

node "$site/scripts/pack-play.mjs" "$work" "$out"
git -C "$engine" rev-parse HEAD > "$out/engine-revision.txt"
