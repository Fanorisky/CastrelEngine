#!/usr/bin/env bash
# Build the static SDL3 that release SDKs contain, because Ubuntu 24.04 does not package it.
# Usage: tools/linux-sdl.sh PREFIX
set -euo pipefail
version=3.4.22
sha256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
prefix=$(realpath -m "${1:?Usage: tools/linux-sdl.sh PREFIX}")
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
curl -sSfL --retry 3 -o "$temp/sdl.tar.gz" \
    "https://github.com/libsdl-org/SDL/releases/download/release-$version/SDL3-$version.tar.gz"
echo "$sha256  $temp/sdl.tar.gz" | sha256sum --check --quiet
tar -xzf "$temp/sdl.tar.gz" -C "$temp"
# SDL loads the display and sound libraries at run time, so games start without them.
cmake -S "$temp/SDL3-$version" -B "$temp/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
    -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF \
    -DSDL_DEPS_SHARED=ON -DSDL_LIBUSB=OFF -DSDL_RPATH=OFF
cmake --build "$temp/build"
cmake --install "$temp/build"
install -Dm644 "$temp/SDL3-$version/LICENSE.txt" "$prefix/share/licenses/SDL3/LICENSE.txt"
