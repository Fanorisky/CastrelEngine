#!/usr/bin/env bash
# Usage from an MSYS2 shell: tools/package-windows.sh [release build dir] [output dir] [web runtime]
set -euo pipefail
build=$(realpath "${1:-build}")
dest=$(realpath -m "${2:-dist}")
web=${3:+$(realpath "$3")}
cd "$(dirname "$0")/.."
version=$(tr -d '\r' < "$build/castrel-version.txt")
name="castrel-$version-windows-x86_64"
mkdir -p "$dest"
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
prefix="$temp/$name"
cmake --install "$build" --prefix "$prefix" --strip
git archive HEAD examples docs templates CHANGELOG.md LICENSE SECURITY.md THIRD_PARTY_NOTICES.md |
    tar -xf - -C "$prefix"
cp SDK.md "$prefix/README.md"
licenses="$prefix/share/licenses"
mkdir -p "$licenses/RookLang" "$licenses/CastleVM"
cp deps/RookLang/LICENSE "$licenses/RookLang/"
cp deps/RookLang/deps/CastleVM/LICENSE "$licenses/CastleVM/"
if [[ -n $web ]]; then
    mkdir -p "$prefix/share/castrel"
    cp -R "$web" "$prefix/share/castrel/web"
fi

# Windows has none of these libraries, so they go next to the executables with their licenses.
while read -r library; do
    cp "$library" "$prefix/bin/"
    package=$(pacman -Qqo "$library")
    package=${package#mingw-w64-x86_64-}
    [[ $package != libwinpthread* ]] || package=winpthreads
    if [[ ! -d "/mingw64/share/licenses/$package" ]]; then
        echo "No license files for $package" >&2
        exit 1
    fi
    cp -R "/mingw64/share/licenses/$package" "$licenses/"
done < <(ldd "$prefix"/bin/*.exe | sed -n 's/.* => \(\/mingw64\/bin\/[^ ]*\) .*/\1/p' | sort -u)
cd "$temp"
zip -qr9 "$name.zip" "$name"
sha256sum --text "$name.zip" > "castrel-$version-windows-SHA256SUMS.txt"
mv -f "$name.zip" "castrel-$version-windows-SHA256SUMS.txt" "$dest/"
echo "Created $dest/$name.zip"
