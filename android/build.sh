#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

GAME_DIR="${1:-$REPO_ROOT/examples/workshop}"
if [[ ! -d "$GAME_DIR" ]]; then
    echo "error: game project directory not found: $GAME_DIR" >&2
    exit 1
fi
GAME_DIR="$(cd "$GAME_DIR" && pwd)"
GAME_NAME="$(basename "$GAME_DIR")"

ABI="${CASTREL_ANDROID_ABI:-arm64-v8a}"
if [[ "$ABI" == "x86_64" ]]; then
    VCPKG_TRIPLET="${VCPKG_TARGET_TRIPLET:-x64-android}"
    ROOK_TARGET=x86_64-android-bionic28
elif [[ "$ABI" == "arm64-v8a" ]]; then
    VCPKG_TRIPLET="${VCPKG_TARGET_TRIPLET:-arm64-android}"
    ROOK_TARGET=aarch64-android-bionic28
elif [[ "$ABI" == "armeabi-v7a" ]]; then
    VCPKG_TRIPLET="${VCPKG_TARGET_TRIPLET:-arm-neon-android}"
    ROOK_TARGET=armv7-android-bionic28
else
    echo "error: unsupported CASTREL_ANDROID_ABI='$ABI' (expected arm64-v8a, armeabi-v7a or x86_64)" >&2
    exit 1
fi
MODE="${CASTREL_ANDROID_MODE:-bytecode}"
if [[ "$MODE" != bytecode && "$MODE" != native ]]; then
    echo "error: unsupported CASTREL_ANDROID_MODE='$MODE' (expected bytecode or native)" >&2
    exit 1
fi

# Locate Android SDK (must contain NDK + platforms/android-36).
if [[ -z "${ANDROID_SDK_ROOT:-}" ]]; then
    if [[ -n "${ANDROID_HOME:-}" && -d "${ANDROID_HOME}/ndk" ]]; then
        ANDROID_SDK_ROOT="$ANDROID_HOME"
    elif [[ -d "$HOME/Android/Sdk/ndk" ]]; then
        ANDROID_SDK_ROOT="$HOME/Android/Sdk"
    elif [[ -d "$HOME/.cache/castrel-toolchains/android-sdk/ndk" ]]; then
        ANDROID_SDK_ROOT="$HOME/.cache/castrel-toolchains/android-sdk"
    elif [[ -d "$HOME/android-sdk/ndk" ]]; then
        ANDROID_SDK_ROOT="$HOME/android-sdk"
    fi
fi
if [[ -z "${ANDROID_SDK_ROOT:-}" || ! -d "$ANDROID_SDK_ROOT/ndk" ]]; then
    echo "error: ANDROID_SDK_ROOT with installed NDK not found" >&2
    exit 1
fi
export ANDROID_SDK_ROOT
export ANDROID_HOME="$ANDROID_SDK_ROOT"

PINNED_NDK_VERSION=30.0.16248370
if [[ -z "${CASTREL_NDK_VERSION:-}" ]]; then
    CASTREL_NDK_VERSION="$PINNED_NDK_VERSION"
    if [[ ! -d "$ANDROID_SDK_ROOT/ndk/$CASTREL_NDK_VERSION" ]]; then
        CASTREL_NDK_VERSION="$(ls -1 "$ANDROID_SDK_ROOT/ndk" | sort -V | tail -n 1)"
        if [[ -z "$CASTREL_NDK_VERSION" ]]; then
            echo "error: no NDK in $ANDROID_SDK_ROOT/ndk (install ndk;$PINNED_NDK_VERSION)" >&2
            exit 1
        fi
        echo "warning: NDK $PINNED_NDK_VERSION is not installed, using $CASTREL_NDK_VERSION" >&2
        echo "hint: install ndk;$PINNED_NDK_VERSION or set CASTREL_NDK_VERSION" >&2
    fi
elif [[ ! -d "$ANDROID_SDK_ROOT/ndk/$CASTREL_NDK_VERSION" ]]; then
    echo "error: NDK $CASTREL_NDK_VERSION not found in $ANDROID_SDK_ROOT/ndk" >&2
    exit 1
fi
export ANDROID_NDK_HOME="$ANDROID_SDK_ROOT/ndk/$CASTREL_NDK_VERSION"

# Locate vcpkg and prebuilt Android packages.
VCPKG_ROOT="${VCPKG_ROOT:-$HOME/.cache/castrel-toolchains/vcpkg}"
VCPKG_INSTALLED_DIR="${VCPKG_INSTALLED_DIR:-$HOME/.cache/castrel-toolchains/vcpkg-installed/$VCPKG_TRIPLET}"
if [[ ! -f "$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" ]]; then
    echo "error: VCPKG_ROOT not found at $VCPKG_ROOT" >&2
    exit 1
fi
if [[ ! -d "$VCPKG_INSTALLED_DIR/$VCPKG_TRIPLET" ]]; then
    echo "error: prebuilt vcpkg Android triplet not found at $VCPKG_INSTALLED_DIR/$VCPKG_TRIPLET" >&2
    echo "hint: install via vcpkg with $SCRIPT_DIR/vcpkg.json for triplet $VCPKG_TRIPLET" >&2
    exit 1
fi

# Locate SDL3 source tree.
SDL3_SOURCE_ROOT="${SDL3_SOURCE_ROOT:-/tmp/castrel-android-spike/SDL3-3.4.22}"
if [[ ! -f "$SDL3_SOURCE_ROOT/CMakeLists.txt" || ! -d "$SDL3_SOURCE_ROOT/android-project" ]]; then
    echo "error: SDL3_SOURCE_ROOT with android-project not found at $SDL3_SOURCE_ROOT" >&2
    exit 1
fi

SDL3_SOURCE_ROOT="$(cd "$SDL3_SOURCE_ROOT" && pwd -P)"

# Locate the host Rook compiler for bytecode or C11 generation.
if [[ -z "${ROOK_COMPILER:-}" ]]; then
    for candidate in \
        "$REPO_ROOT/build/rook" \
        "$REPO_ROOT/build-sdl3/rook" \
        "$REPO_ROOT/build-evaluation/sdk/bin/rook" \
        "$(command -v rook 2>/dev/null || true)"; do
        if [[ -n "$candidate" && -x "$candidate" ]]; then
            ROOK_COMPILER="$candidate"
            break
        fi
    done
fi
if [[ -z "${ROOK_COMPILER:-}" || ! -x "$ROOK_COMPILER" ]]; then
    echo "error: host rook compiler not found (set ROOK_COMPILER or build desktop CastrelEngine first)" >&2
    exit 1
fi

# Stage build artifacts outside the git working tree.
BUILD_DIR="${CASTREL_ANDROID_BUILD_DIR:-/tmp/castrel-android-build}"
if [[ "$BUILD_DIR" == "/tmp/castrel-android-build" && ! -e "$BUILD_DIR" ]]; then
    # Avoid exhausting a small tmpfs /tmp when /var/tmp has ample space.
    TMP_AVAIL_KB="$(df -Pk /tmp | awk 'NR==2 {print $4}')"
    if [[ "${TMP_AVAIL_KB:-0}" -lt 2097152 && -d /var/tmp ]]; then
        mkdir -p /var/tmp/castrel-android-build
        ln -s /var/tmp/castrel-android-build "$BUILD_DIR"
    fi
fi
mkdir -p "$BUILD_DIR"
BUILD_DIR_REAL="$(cd "$BUILD_DIR" && pwd -P)"
source "$REPO_ROOT/tools/stage-game.sh"
castrel_stage_game "$ROOK_COMPILER" "$GAME_DIR" "$BUILD_DIR_REAL" "$ROOK_TARGET" "$MODE"

# CMake resolves both verified pins when no explicit override is provided.
CASTLEVM_SOURCE_ROOT="${CASTLEVM_SOURCE_ROOT:-}"
if [[ -n "$CASTLEVM_SOURCE_ROOT" ]]; then
    if [[ ! -f "$CASTLEVM_SOURCE_ROOT/CMakeLists.txt" ]]; then
        echo "error: invalid CASTLEVM_SOURCE_ROOT: $CASTLEVM_SOURCE_ROOT" >&2
        exit 1
    fi
    CASTLEVM_SOURCE_ROOT="$(cd "$CASTLEVM_SOURCE_ROOT" && pwd -P)"
fi

STAGE_PROJECT="$BUILD_DIR_REAL/android-project"
mkdir -p "$STAGE_PROJECT/app/src/main/java/org/libsdl/app" "$STAGE_PROJECT/app/src/main/java/org/castrel"
mkdir -p "$STAGE_PROJECT/app/src/main/assets/castrel/assets"
mkdir -p "$STAGE_PROJECT/gradle/wrapper"

# Copy clean Gradle/Android templates from repo and SDL3 Java/wrapper runtime.
cp -f "$SCRIPT_DIR/project/build.gradle" "$STAGE_PROJECT/build.gradle"
cp -f "$SCRIPT_DIR/project/settings.gradle" "$STAGE_PROJECT/settings.gradle"
cp -f "$SCRIPT_DIR/project/gradle.properties" "$STAGE_PROJECT/gradle.properties"
cp -f "$SCRIPT_DIR/project/gradle/wrapper/gradle-wrapper.properties" \
    "$STAGE_PROJECT/gradle/wrapper/gradle-wrapper.properties"
cp -f "$SDL3_SOURCE_ROOT/android-project/gradlew" "$STAGE_PROJECT/gradlew"
chmod +x "$STAGE_PROJECT/gradlew"
cp -f "$SDL3_SOURCE_ROOT/android-project/gradle/wrapper/gradle-wrapper.jar" \
    "$STAGE_PROJECT/gradle/wrapper/gradle-wrapper.jar"

cp -f "$SCRIPT_DIR/project/app/build.gradle" "$STAGE_PROJECT/app/build.gradle"
cp -f "$SCRIPT_DIR/project/app/proguard-rules.pro" "$STAGE_PROJECT/app/proguard-rules.pro"
cp -f "$SCRIPT_DIR/project/app/src/main/AndroidManifest.xml" \
    "$STAGE_PROJECT/app/src/main/AndroidManifest.xml"
mkdir -p "$STAGE_PROJECT/app/src/main/res/values"
cp -f "$SCRIPT_DIR/project/app/src/main/res/values/"*.xml \
    "$STAGE_PROJECT/app/src/main/res/values/"
if [[ "$GAME_NAME" != workshop ]]; then
    # Use a plain resource label even for project paths containing XML syntax.
    label="${GAME_NAME//[^a-zA-Z0-9 _-]/_}"
    printf '<resources><string name="app_name">%s</string></resources>\n' \
        "${label^}" > "$STAGE_PROJECT/app/src/main/res/values/strings.xml"
fi

cp -f "$SDL3_SOURCE_ROOT/android-project/app/src/main/java/org/libsdl/app/"*.java \
    "$STAGE_PROJECT/app/src/main/java/org/libsdl/app/"
cp -f "$SCRIPT_DIR/project/app/src/main/java/org/castrel/"*.java \
    "$STAGE_PROJECT/app/src/main/java/org/castrel/"
for density in mipmap-mdpi mipmap-hdpi mipmap-xhdpi mipmap-xxhdpi mipmap-xxxhdpi; do
    if [[ -d "$SDL3_SOURCE_ROOT/android-project/app/src/main/res/$density" ]]; then
        mkdir -p "$STAGE_PROJECT/app/src/main/res/$density"
        cp -f "$SDL3_SOURCE_ROOT/android-project/app/src/main/res/$density/"* \
            "$STAGE_PROJECT/app/src/main/res/$density/"
    fi
done

# Configure local.properties (use system CMake when SDK CMake is absent).
{
    echo "sdk.dir=$ANDROID_SDK_ROOT"
    if [[ ! -d "$ANDROID_SDK_ROOT/cmake" ]]; then
        CMAKE_BIN="$(command -v cmake)"
        CMAKE_PREFIX="$(cd "$(dirname "$CMAKE_BIN")/.." && pwd)"
        echo "cmake.dir=$CMAKE_PREFIX"
    fi
} > "$STAGE_PROJECT/local.properties"

# Native mode embeds the C11 program directly in libmain.so.
CASTREL_ASSETS_DST="$STAGE_PROJECT/app/src/main/assets/castrel"
rm -rf "$CASTREL_ASSETS_DST"
mkdir -p "$CASTREL_ASSETS_DST"

if [[ "$MODE" == bytecode ]]; then
    cp "$CASTREL_GAME_STAGE/game.rbc" "$CASTREL_ASSETS_DST/game.rbc"
fi

# The format is described in src/runtime/pack.hpp.
python3 - "$GAME_DIR/assets" "$CASTREL_ASSETS_DST/game.pak" <<'PY'
import json, pathlib, sys
root, output = map(pathlib.Path, sys.argv[1:])
files = sorted(path for path in root.rglob("*") if path.is_file())
index = json.dumps([[f"assets/{path.relative_to(root).as_posix()}", path.stat().st_size] for path in files]).encode()
output.write_bytes(b"CSTL" + len(index).to_bytes(4, "little") + index + b"".join(path.read_bytes() for path in files))
print(f"Packed {len(files)} asset file(s)")
PY

GRADLE_TASK="${CASTREL_GRADLE_TASK:-assembleDebug}"
APP_ID="${CASTREL_APPLICATION_ID:-org.castrel.${GAME_NAME//-/_}}"

(
    cd "$STAGE_PROJECT"
    ./gradlew --no-daemon "$GRADLE_TASK" \
        -PCASTREL_ANDROID_ABI="$ABI" \
        -PCASTREL_GAME_STAGE="$CASTREL_GAME_STAGE" \
        -PCASTREL_ANDROID_MODE="$MODE" \
        -PVCPKG_TARGET_TRIPLET="$VCPKG_TRIPLET" \
        -PVCPKG_ROOT="$VCPKG_ROOT" \
        -PVCPKG_INSTALLED_DIR="$VCPKG_INSTALLED_DIR" \
        -PCASTREL_SOURCE_ROOT="$REPO_ROOT" \
        -PCASTLEVM_SOURCE_ROOT="$CASTLEVM_SOURCE_ROOT" \
        -PSDL3_SOURCE_ROOT="$SDL3_SOURCE_ROOT" \
        -PCASTREL_ANDROID_SRC_DIR="$SCRIPT_DIR/src" \
        -PCASTREL_CMAKE_PATH="$SCRIPT_DIR/CMakeLists.txt" \
        -PCASTREL_APPLICATION_ID="$APP_ID" \
        -PCASTREL_NDK_VERSION="$CASTREL_NDK_VERSION"
)

OUTPUTS="$STAGE_PROJECT/app/build/outputs"
case "$GRADLE_TASK" in
    *bundleRelease) PACKAGE_SRC="$OUTPUTS/bundle/release/app-release.aab" ;;
    *bundle*) PACKAGE_SRC="$OUTPUTS/bundle/debug/app-debug.aab" ;;
    *Release*) PACKAGE_SRC="$OUTPUTS/apk/release/app-release-unsigned.apk" ;;
    *) PACKAGE_SRC="$OUTPUTS/apk/debug/app-debug.apk" ;;
esac
EXTENSION="${PACKAGE_SRC##*.}"
PACKAGE_OUT="$BUILD_DIR/castrel-${GAME_NAME}-${ABI}"
if [[ "$MODE" == native ]]; then PACKAGE_OUT+="-native"; fi
PACKAGE_OUT+=".$EXTENSION"
cp -f "$PACKAGE_SRC" "$PACKAGE_OUT"

echo "Built Castrel Android ${EXTENSION^^}: $PACKAGE_OUT ($(du -h "$PACKAGE_OUT" | cut -f1))"
