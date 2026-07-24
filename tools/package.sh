#!/usr/bin/env bash
# Usage from the repository root: tools/package.sh [release build dir] [output dir]
set -euo pipefail
build=$(realpath "${1:-build}")
dest=$(realpath -m "${2:-dist}")
root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"
version=$(<"$build/castrel-version.txt")
name="castrel-$version"
sdk="$name-linux-$(uname -m)"
mkdir -p "$dest"
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
source_tree="$temp/$name"
prefix="$temp/$sdk"
mkdir "$source_tree"

# Ship only project files from a checkout. The fallback also permits running
# this script in a freshly extracted source archive without Git installed.
files=(.gitmodules CMakeLists.txt README.md SDK.md CONTRIBUTING.md CHANGELOG.md ROADMAP.md LICENSE SECURITY.md THIRD_PARTY_NOTICES.md
       .gitignore .editorconfig .clang-format .github android cmake deps docs examples extensions templates lib src tests tools web website)
if [[ -e .git ]] && command -v git >/dev/null; then
    git ls-files --cached --recurse-submodules -z -- "${files[@]}" |
        tar -cf - --no-recursion --null -T - | tar -C "$source_tree" -xf -
    for path in deps/RookLang deps/RookLang/deps/CastleVM; do
        git -C "$path" rev-parse HEAD > "$source_tree/$path/.revision"
    done
else
    tar --exclude=.git --exclude=node_modules --exclude=out --exclude=dist --exclude='*.rbc' --exclude=__pycache__ \
        --exclude='*.o' --exclude='*.a' -cf - "${files[@]}" | tar -C "$source_tree" -xf -
fi

for path in deps/RookLang/registry/index.json deps/RookLang/deps/CastleVM/CMakeLists.txt; do
    if [[ ! -s "$source_tree/$path" ]]; then
        echo "Missing $path. Run git submodule update --init --recursive." >&2
        exit 1
    fi
done
cmake --install "$build" --prefix "$prefix" --strip
cp -R "$source_tree"/{examples,docs,src,tests,tools,CONTRIBUTING.md,CHANGELOG.md,ROADMAP.md} "$prefix/"
mkdir -p "$prefix/lib" "$prefix/deps"
cp -R "$source_tree/deps/cgltf" "$prefix/deps/"
cp -R "$source_tree/lib/." "$prefix/lib/"
cp "$source_tree/README.md" "$prefix/BUILD.md"
cp "$source_tree/SDK.md" "$prefix/README.md"
cp "$source_tree/SDK.md" "$prefix/SDK.md"
cp "$source_tree/LICENSE" "$prefix/LICENSE"
cp "$source_tree/SECURITY.md" "$prefix/SECURITY.md"
cp "$source_tree/THIRD_PARTY_NOTICES.md" "$prefix/THIRD_PARTY_NOTICES.md"
sed -i 's/(README.md#build-on-linux)/(BUILD.md#build-on-linux)/g' "$prefix/CONTRIBUTING.md"
cp -R "$source_tree/templates" "$prefix/"
mkdir -p "$prefix/share/licenses/RookLang" "$prefix/share/licenses/CastleVM"
cp "$source_tree/deps/RookLang/LICENSE" "$prefix/share/licenses/RookLang/"
cp "$source_tree/deps/RookLang/deps/CastleVM/LICENSE" "$prefix/share/licenses/CastleVM/"

for project in platformer runner towers.rook form gltf-scene; do
    game=${project%.rook}
    if [[ "$project" == "gltf-scene" ]]; then
        game=island
    fi
    ROOK_HOME="$prefix" "$prefix/bin/rook" bundle "$prefix/examples/$project" -o "$prefix/games/$game"
    strip "$prefix/games/$game/$game"
    # The SDK takes these libraries from the system, as THIRD_PARTY_NOTICES.md says.
    rm -rf "$prefix/games/$game/lib"
done

tar -C "$temp" -czf "$dest/$sdk.tar.gz" "$sdk"
tar -C "$temp" -czf "$dest/$name-source.tar.gz" "$name"
(cd "$dest" && sha256sum "$sdk.tar.gz" "$name-source.tar.gz" > "$name-SHA256SUMS.txt")
echo "Created $dest/$sdk.tar.gz and $dest/$name-source.tar.gz"
