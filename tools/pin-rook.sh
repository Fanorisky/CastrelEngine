#!/usr/bin/env bash
# Stage the gitlink for an upstream Rook release and its matching CastleVM.
set -euo pipefail
upstream=$(realpath "${1:?Usage: tools/pin-rook.sh PATH [COMMIT]}")
commit=$(git -C "$upstream" rev-parse --verify "${2:-HEAD}^{commit}")
cd "$(dirname "$0")/.."
git -C "$upstream" show "$commit:CMakeLists.txt" | grep '^project(RookLang ' >/dev/null
git -C "$upstream" cat-file -e "$commit:registry/index.json"
git -C "$upstream" ls-tree "$commit" deps/CastleVM | grep '^160000 commit ' >/dev/null
if [[ ! -e deps/RookLang/.git ]]; then
    git submodule update --init -- deps/RookLang
fi
git -C deps/RookLang fetch --no-tags "$upstream" "$commit"
git -C deps/RookLang switch --detach "$commit"
git -C deps/RookLang submodule update --init --recursive
git add deps/RookLang
echo "Pinned RookLang $commit"
