#!/usr/bin/env bash
# Build the runtime that `rook build --target android` packs games into.
# Usage: tools/android-runtime.sh OUTPUT [ABI...]
# Needs the Android toolchain described in android/README.md. VCPKG_INSTALLED_DIR may
# hold every triplet. Tool paths come from the same variables as android/build.sh.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
out=$(realpath -m "${1:?usage: tools/android-runtime.sh OUTPUT [ABI...]}")
shift
if [[ $# -eq 0 ]]; then set -- arm64-v8a armeabi-v7a x86_64; fi
if [[ -e "$out" ]]; then
    echo "error: $out already exists" >&2
    exit 1
fi
version=$(sed -n 's/^project(CastrelEngine VERSION \([0-9.]*\).*/\1/p' "$root/CMakeLists.txt")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
stage="$work/runtime"
mkdir -p "$stage/lib"
for abi in "$@"; do
    # Any game without plugins produces the same bytecode runner.
    CASTREL_ANDROID_ABI=$abi CASTREL_ANDROID_MODE=bytecode CASTREL_GRADLE_TASK=assembleRelease \
        CASTREL_ANDROID_BUILD_DIR="$work/build-$abi" "$root/android/build.sh" "$root/examples/chess"
    mkdir "$work/$abi"
    (cd "$work/$abi" && jar xf "$work/build-$abi/castrel-chess-$abi.apk")
    cp -R "$work/$abi/lib/$abi" "$stage/lib/"
    native=$(dirname "$(find "$work/build-$abi" -name CMakeCache.txt -path "*/$abi/*" | head -1)")
    cmake --build "$native" --target rook castrel_egl
    mkdir -p "$stage/tools/$abi"
    strip=$(sed -n 's/^CMAKE_STRIP:FILEPATH=//p' "$native/CMakeCache.txt")
    for file in librook.so libcastrel_egl.so; do
        "$strip" -o "$stage/tools/$abi/$file" "$(find "$native" "$work/build-$abi/android-project/app/build" -name "$file" -type f | head -1)"
    done
    project="$work/build-$abi/android-project/app/src/main"
done
cp "$work/$1"/*.dex "$stage/"
cp -R "$project/res" "$stage/"
# Native code of a game compiles against these headers.
castle="${CASTLEVM_SOURCE_ROOT:-$root/deps/RookLang/deps/CastleVM}"
mkdir -p "$stage/include/rook"
cp "$castle"/include/rook/{castle.h,compiled.h,plugin.h,builtins.inc} "$stage/include/rook/"
# The compiler for phones reads its library from the same folders as on a computer.
rook="${CASTREL_ROOK_SOURCE:-$root/deps/RookLang}"
mkdir -p "$stage/rook/share/rook" "$stage/rook/share/rook-templates"
cp -R "$rook/lib/." "$root/lib/." "$stage/rook/share/rook/"
cp "$root/templates/game.rk" "$stage/rook/share/rook-templates/"
# Games compile their Android code against the same classes.
sdk="${ANDROID_SDK_ROOT:-$ANDROID_HOME}"
mkdir "$work/classes"
javac -nowarn -Xlint:-options -source 11 -target 11 -encoding UTF-8 \
    -classpath "$sdk/platforms/android-36/android.jar" -d "$work/classes" \
    $(find "$project/java" -name '*.java')
jar --create --file "$stage/classes.jar" --no-manifest -C "$work/classes" .
# Games with libraries from Google or Kotlin use Gradle.
sdl="${SDL3_SOURCE_ROOT:-/tmp/castrel-android-spike/SDL3-3.4.22}/android-project"
mkdir -p "$stage/gradle/gradle/wrapper"
cp "$sdl/gradlew" "$sdl/gradlew.bat" "$stage/gradle/"
cp "$sdl/gradle/wrapper/gradle-wrapper.jar" "$stage/gradle/gradle/wrapper/"
cp "$root/android/project/gradle/wrapper/gradle-wrapper.properties" "$stage/gradle/gradle/wrapper/"
cp "$root/android/template/"* "$stage/gradle/"
cp "$root/android/project/app/src/main/AndroidManifest.xml" "$stage/"
# The statically linked libraries require their notices in every package.
mkdir "$stage/licenses"
cp "$root/LICENSE" "$stage/licenses/Castrel.txt"
cp "${SDL3_SOURCE_ROOT:-/tmp/castrel-android-spike/SDL3-3.4.22}/LICENSE.txt" "$stage/licenses/SDL3.txt"
case $1 in arm64-v8a) triplet=arm64-android ;; armeabi-v7a) triplet=arm-neon-android ;; *) triplet=x64-android ;; esac
cp "$root/deps/cgltf/LICENSE" "$stage/licenses/cgltf.txt"
sed -n '/Source: https:\/\/github.com\/zserge\/jsmn/,/THE SOFTWARE\.$/s/^ \* \{0,1\}//p' \
    "$root/deps/cgltf/cgltf.h" > "$stage/licenses/jsmn.txt"
cp "$castle/LICENSE" "$stage/licenses/CastleVM.txt"
for archive in "$castle"/cmake/vendor/*.tar.gz; do
    library=$(basename "$archive" .tar.gz)
    entry=$(tar -tzf "$archive" | grep -E '^([^/]+/)?LICENSE$')
    tar -xzOf "$archive" "$entry" > "$stage/licenses/$library.txt"
done
packages="${VCPKG_INSTALLED_DIR:-$HOME/.cache/castrel-toolchains/vcpkg-installed/$triplet}/$triplet/share"
for notice in "$packages"/*/copyright; do
    library=$(basename "$(dirname "$notice")")
    if [[ $library != vcpkg-* ]]; then cp "$notice" "$stage/licenses/$library.txt"; fi
done
abis=$(printf ', "%s"' "$@")
printf '{"castrel": "%s", "abis": [%s]}\n' "$version" "${abis:2}" > "$stage/runtime.json"
mkdir -p "$(dirname "$out")"
cp -R "$stage" "$out"
echo "Created $out"
