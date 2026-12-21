#!/usr/bin/env bash
# Export the minimum source inputs for a reproducible, offline dependency build.
set -euo pipefail
upstream=$(realpath "${1:?Usage: tools/pin-rook.sh PATH [COMMIT]}")
commit=$(git -C "$upstream" rev-parse --verify "${2:-HEAD}^{commit}")
cd "$(dirname "$0")/.."
mkdir -p deps
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
git -C "$upstream" show "$commit:CMakeLists.txt" | grep '^project(RookLang ' >/dev/null
paths=(CMakeLists.txt cmake include src lib deps)
for notice in LICENSE LICENSE.md LICENSE.txt COPYING NOTICE NOTICE.md NOTICE.txt THIRD_PARTY_NOTICES.md; do
    if git -C "$upstream" cat-file -e "$commit:$notice" 2>/dev/null; then
        paths+=("$notice")
    fi
done
git -C "$upstream" archive --format=tar.gz "$commit" -- "${paths[@]}" > "$stage/RookLang.tar.gz"
sha=$(sha256sum "$stage/RookLang.tar.gz" | cut -d' ' -f1)
printf '%s\n' "set(UPSTREAM_COMMIT $commit)" "set(ARCHIVE_SHA256 $sha)" > "$stage/RookLang.cmake"
mv "$stage"/RookLang.{cmake,tar.gz} deps/
echo "Pinned RookLang $commit"
