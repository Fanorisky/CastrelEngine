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
elif [[ "$ABI" == "arm64-v8a" ]]; then
    VCPKG_TRIPLET="${VCPKG_TARGET_TRIPLET:-arm64-android}"
else
    echo "error: unsupported CASTREL_ANDROID_ABI='$ABI' (expected arm64-v8a or x86_64)" >&2
    exit 1
fi

# Locate Android SDK (must contain NDK + platforms/android-36).
if [[ -z "${ANDROID_SDK_ROOT:-}" ]]; then
    if [[ -n "${ANDROID_HOME:-}" && -d "${ANDROID_HOME}/ndk" ]]; then
        ANDROID_SDK_ROOT="$ANDROID_HOME"
    elif [[ -d "/root/.cache/castrel-toolchains/android-sdk/ndk" ]]; then
        ANDROID_SDK_ROOT="/root/.cache/castrel-toolchains/android-sdk"
    elif [[ -d "/root/android-sdk/ndk" ]]; then
        ANDROID_SDK_ROOT="/root/android-sdk"
    fi
fi
if [[ -z "${ANDROID_SDK_ROOT:-}" || ! -d "$ANDROID_SDK_ROOT/ndk" ]]; then
    echo "error: ANDROID_SDK_ROOT with installed NDK not found" >&2
    exit 1
fi
export ANDROID_SDK_ROOT
export ANDROID_HOME="$ANDROID_SDK_ROOT"

if [[ -z "${CASTREL_NDK_VERSION:-}" ]]; then
    CASTREL_NDK_VERSION="$(ls -1 "$ANDROID_SDK_ROOT/ndk" | sort -V | tail -n 1)"
fi
export ANDROID_NDK_HOME="$ANDROID_SDK_ROOT/ndk/$CASTREL_NDK_VERSION"

# Locate vcpkg and prebuilt Android packages.
VCPKG_ROOT="${VCPKG_ROOT:-/root/.cache/castrel-toolchains/vcpkg}"
VCPKG_INSTALLED_DIR="${VCPKG_INSTALLED_DIR:-/root/.cache/castrel-toolchains/vcpkg-installed/$VCPKG_TRIPLET}"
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

# Locate host Rook compiler to emit .rbc bytecode.
if [[ -z "${ROOK_COMPILER:-}" ]]; then
    for candidate in \
        "$REPO_ROOT/build-sdl3/rook" \
        "$REPO_ROOT/build/rook" \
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

# Locate or extract CastleVM source matching CastrelEngine's pinned RookLang tarball.
CASTLEVM_SOURCE_ROOT="${CASTLEVM_SOURCE_ROOT:-}"
if [[ -z "$CASTLEVM_SOURCE_ROOT" ]]; then
    if [[ -f "/tmp/castrel-android-spike/castlevm-src/CMakeLists.txt" ]]; then
        CASTLEVM_SOURCE_ROOT="/tmp/castrel-android-spike/castlevm-src"
    elif [[ -f "$REPO_ROOT/deps/RookLang.tar.gz" ]]; then
        CASTLEVM_SOURCE_ROOT="$BUILD_DIR_REAL/castlevm-src"
        if [[ ! -f "$CASTLEVM_SOURCE_ROOT/CMakeLists.txt" ]]; then
            rm -rf "$BUILD_DIR_REAL/rooklang-extract" "$CASTLEVM_SOURCE_ROOT"
            mkdir -p "$BUILD_DIR_REAL/rooklang-extract" "$CASTLEVM_SOURCE_ROOT"
            tar -xzf "$REPO_ROOT/deps/RookLang.tar.gz" -C "$BUILD_DIR_REAL/rooklang-extract"
            CASTLEVM_TARBALL="$(find "$BUILD_DIR_REAL/rooklang-extract" -name 'CastleVM*.tar.gz' | head -n 1)"
            if [[ -z "$CASTLEVM_TARBALL" ]]; then
                echo "error: could not locate nested CastleVM tarball inside deps/RookLang.tar.gz" >&2
                exit 1
            fi
            tar -xzf "$CASTLEVM_TARBALL" --strip-components=1 -C "$CASTLEVM_SOURCE_ROOT"
            rm -rf "$BUILD_DIR_REAL/rooklang-extract"
        fi
    elif [[ -f "/root/CastleVM/CMakeLists.txt" ]]; then
        CASTLEVM_SOURCE_ROOT="/root/CastleVM"
    fi
fi
if [[ -z "$CASTLEVM_SOURCE_ROOT" || ! -f "$CASTLEVM_SOURCE_ROOT/CMakeLists.txt" ]]; then
    echo "error: CASTLEVM_SOURCE_ROOT not found" >&2
    exit 1
fi

STAGE_PROJECT="$BUILD_DIR_REAL/android-project"
mkdir -p "$STAGE_PROJECT/app/src/main/java/org/libsdl/app"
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

cp -f "$SDL3_SOURCE_ROOT/android-project/app/src/main/java/org/libsdl/app/"*.java \
    "$STAGE_PROJECT/app/src/main/java/org/libsdl/app/"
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

# Compile Rook game project to .rbc bytecode and stage its assets + manifest.
CASTREL_ASSETS_DST="$STAGE_PROJECT/app/src/main/assets/castrel"
rm -rf "$CASTREL_ASSETS_DST"
mkdir -p "$CASTREL_ASSETS_DST/assets"

echo "Compiling Rook game ($GAME_DIR) -> $CASTREL_ASSETS_DST/game.rbc"
"$ROOK_COMPILER" build "$GAME_DIR" -o "$CASTREL_ASSETS_DST/game.rbc"

if [[ -d "$GAME_DIR/assets" ]]; then
    cp -a "$GAME_DIR/assets/." "$CASTREL_ASSETS_DST/assets/"
fi
(
    cd "$CASTREL_ASSETS_DST/assets"
    find . -type f | sed 's|^\./||' | LC_ALL=C sort
) > "$CASTREL_ASSETS_DST/assets.txt"

echo "Staged $(wc -l < "$CASTREL_ASSETS_DST/assets.txt") asset file(s) for $GAME_NAME"

GRADLE_TASK="${CASTREL_GRADLE_TASK:-assembleDebug}"
APP_ID="${CASTREL_APPLICATION_ID:-org.castrel.$GAME_NAME}"

(
    cd "$STAGE_PROJECT"
    ./gradlew --no-daemon "$GRADLE_TASK" \
        -PCASTREL_ANDROID_ABI="$ABI" \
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

APK_SRC="$STAGE_PROJECT/app/build/outputs/apk/debug/app-debug.apk"
if [[ "$GRADLE_TASK" == *Release* ]]; then
    APK_SRC="$STAGE_PROJECT/app/build/outputs/apk/release/app-release-unsigned.apk"
fi
APK_OUT="$BUILD_DIR/castrel-${GAME_NAME}-${ABI}.apk"
cp -f "$APK_SRC" "$APK_OUT"

echo "Built Castrel Android APK: $APK_OUT ($(du -h "$APK_OUT" | cut -f1))"
