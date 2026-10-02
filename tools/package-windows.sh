#!/usr/bin/env bash
# Usage from an MSYS2 shell: tools/package-windows.sh [release build dir] [output dir] [web runtime] [Android runtime]
set -euo pipefail
build=$(realpath "${1:-build}")
dest=$(realpath -m "${2:-dist}")
web=${3:+$(realpath "$3")}
android=${4:+$(realpath "$4")}
cd "$(dirname "$0")/.."
version=$(tr -d '\r' < "$build/castrel-version.txt")
name="castrel-$version-windows-x86_64"
mkdir -p "$dest"
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
prefix="$temp/$name"
cmake --install "$build" --prefix "$prefix" --strip
git archive HEAD examples docs templates CHANGELOG.md ROADMAP.md LICENSE SECURITY.md THIRD_PARTY_NOTICES.md |
    tar -xf - -C "$prefix"
cp SDK.md "$prefix/README.md"
licenses="$prefix/share/licenses"
mkdir -p "$licenses/RookLang" "$licenses/CastleVM"
cp deps/RookLang/LICENSE "$licenses/RookLang/"
cp deps/RookLang/deps/CastleVM/LICENSE "$licenses/CastleVM/"
mkdir -p "$prefix/share/castrel"
if [[ -n $web ]]; then cp -R "$web" "$prefix/share/castrel/web"; fi
if [[ -n $android ]]; then cp -R "$android" "$prefix/share/castrel/android"; fi

# Windows has none of these libraries, so they go next to the executables with their licenses.
while read -r library; do
    cp "$library" "$prefix/bin/"
    package=$(pacman -Qqo "$library")
    folder=$(pacman -Qlq "$package" | grep '/share/licenses/[^/]*/$' || true)
    case $package:$folder in
        *-lame:) mkdir -p "$licenses/lame" && cp "$MINGW_PREFIX/share/licenses/libsndfile/COPYING" "$licenses/lame/" ;;
        *-libvorbis:) mkdir -p "$licenses/libvorbis" && cp tools/licenses/libvorbis.txt "$licenses/libvorbis/COPYING" ;;
        *:) echo "No license files for $package" >&2; exit 1 ;;
        *) cp -R "$folder" "$licenses/" ;;
    esac
done < <(ldd "$prefix"/bin/*.exe | sed -n "s|.* => \($MINGW_PREFIX/bin/[^ ]*\) .*|\1|p" | sort -u)
cd "$temp"
zip -qr9 "$name.zip" "$name"
sha256sum --text "$name.zip" > "castrel-$version-windows-SHA256SUMS.txt"
mv -f "$name.zip" "castrel-$version-windows-SHA256SUMS.txt" "$dest/"
echo "Created $dest/$name.zip"
