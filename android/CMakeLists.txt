cmake_minimum_required(VERSION 3.20)
project(CastrelAndroid LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)

if(NOT DEFINED CASTREL_SOURCE_ROOT OR "${CASTREL_SOURCE_ROOT}" STREQUAL "")
    get_filename_component(CASTREL_SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
endif()
if(NOT DEFINED SDL3_SOURCE_ROOT OR "${SDL3_SOURCE_ROOT}" STREQUAL "")
    set(SDL3_SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/SDL")
endif()
include("${CASTREL_SOURCE_ROOT}/cmake/SourceDependency.cmake")
castrel_dependency(CastleVM CASTLEVM_SOURCE_ROOT castle_source)
if(NOT DEFINED CASTREL_ANDROID_SRC_DIR OR "${CASTREL_ANDROID_SRC_DIR}" STREQUAL "")
    set(CASTREL_ANDROID_SRC_DIR "${CMAKE_CURRENT_LIST_DIR}/src")
endif()

# Keep SDL3 lean and disable desktop/test targets on Android.
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory("${SDL3_SOURCE_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/sdl3")

find_package(ZLIB REQUIRED)
find_package(PNG REQUIRED)
find_package(JPEG REQUIRED)
find_package(Freetype REQUIRED)
find_package(Vorbis CONFIG REQUIRED)
find_package(nlohmann_json 3.9 CONFIG REQUIRED)

set(CASTLEVM_PLATFORM_TARGET castrel_platform)
set(CASTLEVM_PLATFORM_PACKAGE CastrelEngine)

add_library(castrel_platform STATIC
    "${CASTREL_SOURCE_ROOT}/src/runtime/platform.cpp"
    "${CASTREL_SOURCE_ROOT}/src/runtime/input.cpp"
    "${CASTREL_SOURCE_ROOT}/src/runtime/audio.cpp"
    "${CASTREL_SOURCE_ROOT}/src/runtime/decoder_vorbisfile.cpp"
    "${CASTREL_SOURCE_ROOT}/src/runtime/documents.cpp"
    "${CASTREL_SOURCE_ROOT}/src/runtime/embed.cpp"
    "${CASTREL_SOURCE_ROOT}/src/runtime/files.cpp"
    "${CASTREL_SOURCE_ROOT}/src/runtime/panel.cpp"
    "${CASTREL_SOURCE_ROOT}/src/runtime/monitor.cpp"
    "${CASTREL_SOURCE_ROOT}/src/runtime/report.cpp"
    "${CASTREL_SOURCE_ROOT}/src/runtime/text.cpp"
    "${CASTREL_SOURCE_ROOT}/src/runtime/aseprite.cpp"
    "${CASTREL_SOURCE_ROOT}/src/runtime/images.cpp"
    "${CASTREL_SOURCE_ROOT}/src/runtime/assets.cpp"
    "${CASTREL_SOURCE_ROOT}/src/graphics/gauge.cpp"
    "${CASTREL_SOURCE_ROOT}/src/graphics/gl.cpp"
    "${CASTREL_SOURCE_ROOT}/src/graphics/canvas.cpp"
    "${CASTREL_SOURCE_ROOT}/src/graphics/shapes.cpp"
    "${CASTREL_SOURCE_ROOT}/src/graphics/effects.cpp"
    "${CASTREL_SOURCE_ROOT}/src/graphics/geometry.cpp"
    "${CASTREL_SOURCE_ROOT}/src/graphics/animation.cpp"
    "${CASTREL_SOURCE_ROOT}/src/graphics/gltf.cpp"
    "${CASTREL_SOURCE_ROOT}/src/graphics/scene.cpp"
    "${CASTREL_SOURCE_ROOT}/src/graphics/rig.cpp"
    "${CASTREL_SOURCE_ROOT}/src/graphics/world.cpp"
    "${CASTREL_SOURCE_ROOT}/src/graphics/blocks.cpp"
    "${CASTREL_SOURCE_ROOT}/src/graphics/collide.cpp"
    "${CASTREL_SOURCE_ROOT}/src/graphics/layers.cpp"
    "${CASTREL_SOURCE_ROOT}/src/graphics/clouds.cpp"
    "${CASTREL_SOURCE_ROOT}/src/graphics/film.cpp" "${CASTREL_SOURCE_ROOT}/src/graphics/surroundings.cpp"
    "${CASTREL_SOURCE_ROOT}/src/graphics/pipeline.cpp"
    "${CASTREL_SOURCE_ROOT}/src/graphics/compute.cpp"
    "${CASTREL_SOURCE_ROOT}/src/graphics/shading.cpp"
    "${CASTREL_SOURCE_ROOT}/src/graphics/preview.cpp"
    "${CASTREL_SOURCE_ROOT}/src/rksl/parse.cpp"
    "${CASTREL_SOURCE_ROOT}/src/rksl/check.cpp"
    "${CASTREL_SOURCE_ROOT}/src/rksl/evaluate.cpp"
    "${CASTREL_SOURCE_ROOT}/src/rksl/library.cpp"
    "${CASTREL_SOURCE_ROOT}/src/rksl/optimize.cpp"
    "${CASTREL_SOURCE_ROOT}/src/rksl/emit.cpp"
    "${CASTREL_SOURCE_ROOT}/src/rksl/artifact.cpp")
file(STRINGS "${CASTREL_SOURCE_ROOT}/CMakeLists.txt" castrel_version REGEX "^project\\(CastrelEngine VERSION")
string(REGEX MATCH "[0-9.]+" castrel_version "${castrel_version}")
set_source_files_properties("${CASTREL_SOURCE_ROOT}/src/runtime/monitor.cpp" PROPERTIES
    COMPILE_DEFINITIONS CASTREL_VERSION="${castrel_version}")
target_include_directories(castrel_platform PRIVATE "${castle_source}/include"
    "${CASTREL_SOURCE_ROOT}/extensions/frame/native")
target_compile_definitions(castrel_platform PRIVATE CASTREL_AUDIO_VORBISFILE CASTREL_DMA_BUF)
target_compile_options(castrel_platform PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
target_link_libraries(castrel_platform PRIVATE
    $<BUILD_INTERFACE:SDL3::SDL3>
    $<BUILD_INTERFACE:PNG::PNG> $<BUILD_INTERFACE:ZLIB::ZLIB>
    $<BUILD_INTERFACE:JPEG::JPEG>
    $<BUILD_INTERFACE:Freetype::Freetype>
    $<BUILD_INTERFACE:Vorbis::vorbisfile>
    $<BUILD_INTERFACE:nlohmann_json::nlohmann_json>
    GLESv3 EGL android log)
install(TARGETS castrel_platform EXPORT CastrelEngineTargets)
install(EXPORT CastrelEngineTargets NAMESPACE CastrelEngine:: DESTINATION "lib/cmake/CastrelEngine")

# The compiler brings its own copy of CastleVM into the build.
castrel_dependency(RookLang CASTREL_ROOK_SOURCE rook_source)
set(ROOK_CASTLEVM_SOURCE "${castle_source}" CACHE PATH "" FORCE)
add_subdirectory("${rook_source}" "${CMAKE_CURRENT_BINARY_DIR}/rook" EXCLUDE_FROM_ALL)
if(TARGET castlevm)
    set_target_properties(castlevm PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()

add_library(main SHARED "${CASTREL_ANDROID_SRC_DIR}/android_main.cpp")
target_link_libraries(main PRIVATE SDL3::SDL3 android log)
if(CASTREL_GAME_STAGE)
    add_subdirectory("${CASTREL_GAME_STAGE}/plugins" "${CMAKE_CURRENT_BINARY_DIR}/rook-components")
    target_link_libraries(main PRIVATE rook_components)
endif()
set(CASTREL_ANDROID_MODE "bytecode" CACHE STRING "Build bytecode or native C11")
if(CASTREL_ANDROID_MODE STREQUAL "native")
    if(NOT CASTREL_GAME_STAGE OR NOT EXISTS "${CASTREL_GAME_STAGE}/game.c")
        message(FATAL_ERROR "Android native mode requires a staged Rook C11 program")
    endif()
    target_sources(main PRIVATE "${CASTREL_GAME_STAGE}/game.c")
    target_compile_definitions(main PRIVATE ROOK_EMBEDDED)
    target_compile_features(main PRIVATE c_std_11)
    target_compile_options(main PRIVATE -fexceptions -ffp-contract=off)
    target_link_libraries(main PRIVATE CastleVM::castle_runtime)
elseif(CASTREL_ANDROID_MODE STREQUAL "bytecode")
    target_link_libraries(main PRIVATE CastleVM::castle)
    # Native code of a game arrives as libgame.so and calls the runtime in this library, so
    # everything it may need stays in and is visible.
    add_dependencies(main castle_runtime castrel_platform)
    target_link_options(main PRIVATE
        "LINKER:--whole-archive,$<TARGET_FILE:castle_runtime>,$<TARGET_FILE:castrel_platform>,--no-whole-archive"
        "LINKER:--version-script=${CMAKE_CURRENT_LIST_DIR}/exports.map")
else()
    message(FATAL_ERROR "Expected bytecode or native for CASTREL_ANDROID_MODE")
endif()

# Packages with "compiler": true in rook.json carry these beside the libraries. Android only unpacks
# and starts programs with such a name.
add_library(castrel_egl SHARED EXCLUDE_FROM_ALL "${CMAKE_CURRENT_LIST_DIR}/src/egl.cpp")
target_link_libraries(castrel_egl PRIVATE EGL)
target_sources(rook PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/rook.cpp")
set_target_properties(rook PROPERTIES OUTPUT_NAME librook.so)
target_link_options(rook PRIVATE "LINKER:-rpath,$ORIGIN")
target_link_libraries(rook PRIVATE SDL3::SDL3)
add_dependencies(rook castrel_egl)
