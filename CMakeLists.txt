cmake_minimum_required(VERSION 3.20)
project(CastrelEngine VERSION 0.6.0 LANGUAGES C CXX)

include(GNUInstallDirs)
file(WRITE "${PROJECT_BINARY_DIR}/castrel-version.txt" "${PROJECT_VERSION}\n")
include(CMakePackageConfigHelpers)
include(CTest)
# Distributions differ in their libjpeg ABI, and some have no SDL3. A portable SDK contains both.
option(CASTREL_PORTABLE "Put a static SDL3 and libjpeg into libcastrel.a" OFF)
if(CASTREL_PORTABLE)
    find_library(JPEG_LIBRARY NAMES libjpeg.a REQUIRED)
    find_package(SDL3 CONFIG REQUIRED COMPONENTS SDL3-static)
else()
    find_package(SDL3 CONFIG REQUIRED)
endif()
find_package(ZLIB REQUIRED)
find_package(PNG REQUIRED)
find_package(JPEG REQUIRED)
find_package(Freetype REQUIRED)
find_package(nlohmann_json 3.9 REQUIRED)
find_package(OpenGL REQUIRED)
find_package(PkgConfig REQUIRED)
set(CASTREL_AUDIO_DECODER "sndfile" CACHE STRING "Library that decodes audio files")
set_property(CACHE CASTREL_AUDIO_DECODER PROPERTY STRINGS sndfile vorbisfile)
if(NOT CASTREL_AUDIO_DECODER MATCHES "^(sndfile|vorbisfile)$")
    message(FATAL_ERROR "CASTREL_AUDIO_DECODER must be sndfile or vorbisfile")
endif()
pkg_check_modules(CASTREL_AUDIO REQUIRED IMPORTED_TARGET ${CASTREL_AUDIO_DECODER})

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(CASTREL_SANITIZE "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
set(ROOK_SANITIZE ${CASTREL_SANITIZE})
if(CASTREL_SANITIZE)
    add_compile_options(-O1 -fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

set(CASTREL_RKSL_SOURCES src/rksl/parse.cpp src/rksl/check.cpp src/rksl/evaluate.cpp
    src/rksl/optimize.cpp src/rksl/emit.cpp src/rksl/library.cpp src/rksl/artifact.cpp)
add_library(castrel_platform STATIC src/runtime/platform.cpp src/runtime/input.cpp src/runtime/audio.cpp
    src/runtime/decoder_${CASTREL_AUDIO_DECODER}.cpp
    src/runtime/documents.cpp src/runtime/embed.cpp src/runtime/files.cpp src/runtime/panel.cpp src/runtime/monitor.cpp src/runtime/report.cpp src/runtime/text.cpp src/runtime/images.cpp src/runtime/aseprite.cpp src/runtime/assets.cpp
    src/graphics/gauge.cpp src/graphics/gl.cpp src/graphics/canvas.cpp src/graphics/shapes.cpp src/graphics/effects.cpp
    src/graphics/blocks.cpp src/graphics/geometry.cpp src/graphics/collide.cpp src/graphics/film.cpp src/graphics/layers.cpp src/graphics/clouds.cpp src/graphics/surroundings.cpp src/graphics/gltf.cpp src/graphics/animation.cpp src/graphics/scene.cpp src/graphics/rig.cpp src/graphics/world.cpp src/graphics/pipeline.cpp
    src/graphics/compute.cpp src/graphics/shading.cpp ${CASTREL_RKSL_SOURCES})
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(castrel_platform PRIVATE src/graphics/preview.cpp)
    target_compile_definitions(castrel_platform PRIVATE CASTREL_DMA_BUF)
endif()
if(WIN32)
    target_sources(castrel_platform PRIVATE src/graphics/gl_win.cpp)
endif()
add_library(CastrelEngine::castrel_platform ALIAS castrel_platform)
target_compile_features(castrel_platform PUBLIC cxx_std_20)
set_source_files_properties(src/runtime/monitor.cpp PROPERTIES COMPILE_DEFINITIONS CASTREL_VERSION="${PROJECT_VERSION}")
target_link_libraries(castrel_platform PRIVATE PNG::PNG ZLIB::ZLIB OpenGL::GL Freetype::Freetype
    PkgConfig::CASTREL_AUDIO nlohmann_json::nlohmann_json)
set_target_properties(castrel_platform PROPERTIES OUTPUT_NAME castrel)
set(shared_flags -lSDL3 -ljpeg)
if(CASTREL_PORTABLE)
    target_link_libraries(castrel_platform PRIVATE
        $<BUILD_INTERFACE:SDL3::SDL3-static> $<BUILD_INTERFACE:JPEG::JPEG> ${CMAKE_DL_LIBS} m)
    file(GENERATE OUTPUT merge.mri CONTENT "OPEN $<TARGET_FILE_NAME:castrel_platform>
ADDLIB $<TARGET_FILE:SDL3::SDL3-static>
ADDLIB ${JPEG_LIBRARY}
SAVE
END
")
    add_custom_command(TARGET castrel_platform POST_BUILD VERBATIM
        COMMAND sh -c "exec \"$1\" -M < \"$2\"" merge "${CMAKE_AR}" "${PROJECT_BINARY_DIR}/merge.mri"
        WORKING_DIRECTORY $<TARGET_FILE_DIR:castrel_platform>)
    set(shared_flags "")
    find_file(CASTREL_SDL_LICENSE share/licenses/SDL3/LICENSE.txt HINTS "${SDL3_DIR}/../../.." REQUIRED)
    find_file(CASTREL_JPEG_LICENSE NAMES copyright LICENSE.md REQUIRED
        PATHS /usr/share/doc/libjpeg-turbo8-dev /usr/share/doc/libjpeg62-turbo-dev NO_DEFAULT_PATH)
    install(FILES "${CASTREL_SDL_LICENSE}" DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/SDL3")
    install(FILES "${CASTREL_JPEG_LICENSE}" DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/libjpeg-turbo"
        RENAME LICENSE)
else()
    target_link_libraries(castrel_platform PRIVATE SDL3::SDL3 JPEG::JPEG)
endif()
set(audio_libraries -lsndfile)
if(CASTREL_AUDIO_DECODER STREQUAL "vorbisfile")
    target_compile_definitions(castrel_platform PRIVATE CASTREL_AUDIO_VORBISFILE)
    set(audio_libraries -lvorbisfile -lvorbis -logg)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(castrel_platform PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
endif()

# Build both CLIs against the same runtime and include the same platform in AOT builds.
set(CASTLEVM_PLATFORM_TARGET castrel_platform)
set(CASTLEVM_PLATFORM_PACKAGE CastrelEngine)
set(ROOK_EXTRA_MODULES "${PROJECT_SOURCE_DIR}/lib")
set(ROOK_PLATFORM_TOOLS "${PROJECT_BINARY_DIR}/platforms")
set(ROOK_PRODUCT_TITLE "Castrel Engine")
set(ROOK_PRODUCT_VERSION ${PROJECT_VERSION})
set(ROOK_PRODUCT_SITE "https://fanorisky.github.io/CastrelEngine/guide/installation.html")
set(ROOK_INSTALLER "${PROJECT_SOURCE_DIR}/tools/install")
set(ROOK_GAME_TEMPLATE "${PROJECT_SOURCE_DIR}/templates/game.rk")
if(WIN32)
    set(ROOK_EXTRA_NATIVE_FLAGS -lSDL3 -lpng16 -lz -lopengl32 ${audio_libraries} -ljpeg -lfreetype
        -lwinmm -limm32 -lole32 -loleaut32 -lversion -luuid -ladvapi32 -lsetupapi -lshell32
        -ldinput8 -lgdi32 -luser32)
else()
    set(ROOK_EXTRA_NATIVE_FLAGS ${shared_flags} -lpng -lz -lGL ${audio_libraries} -lfreetype -lm)
endif()
set(CASTREL_ROOK_SOURCE "" CACHE PATH "Use a local RookLang checkout instead of the pinned source")
include(cmake/SourceDependency.cmake)
castrel_dependency(RookLang CASTREL_ROOK_SOURCE rook_source)
add_subdirectory("${rook_source}" "${PROJECT_BINARY_DIR}/rook-sdk")
get_target_property(vm_root castle_runtime SOURCE_DIR)
target_include_directories(castrel_platform PRIVATE "${vm_root}/include")
target_include_directories(castrel_platform PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/extensions/frame/native>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

set(castrel_cmake_dir "${CMAKE_INSTALL_LIBDIR}/cmake/CastrelEngine")
configure_package_config_file(cmake/CastrelEngineConfig.cmake.in CastrelEngineConfig.cmake
    INSTALL_DESTINATION "${castrel_cmake_dir}")
write_basic_package_version_file(CastrelEngineConfigVersion.cmake COMPATIBILITY SameMajorVersion)
install(TARGETS castrel_platform EXPORT CastrelEngineTargets)
install(EXPORT CastrelEngineTargets NAMESPACE CastrelEngine:: DESTINATION "${castrel_cmake_dir}")
install(FILES "${PROJECT_BINARY_DIR}/CastrelEngineConfig.cmake"
              "${PROJECT_BINARY_DIR}/CastrelEngineConfigVersion.cmake" DESTINATION "${castrel_cmake_dir}")
install(DIRECTORY lib/ DESTINATION "${CMAKE_INSTALL_DATADIR}/rook" FILES_MATCHING PATTERN "*.rk" PATTERN "*.rook")
install(FILES templates/game.rk DESTINATION "${CMAKE_INSTALL_DATADIR}/rook-templates")
install(FILES extensions/frame/native/castrel/frame.h DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/castrel")
install(DIRECTORY extensions/frame DESTINATION extensions)

# The shader compiler works without the engine, as a library and as a CLI.
add_library(castrel_rksl STATIC ${CASTREL_RKSL_SOURCES})
add_library(CastrelEngine::castrel_rksl ALIAS castrel_rksl)
target_compile_features(castrel_rksl PUBLIC cxx_std_20)
target_link_libraries(castrel_rksl PRIVATE $<BUILD_INTERFACE:nlohmann_json::nlohmann_json>)
add_executable(rkslc tools/rksl/main.cpp)
target_link_libraries(rkslc PRIVATE castrel_rksl)
target_compile_definitions(rkslc PRIVATE CASTREL_VERSION="${PROJECT_VERSION}")
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(castrel_rksl PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(rkslc PRIVATE -Wall -Wextra -Wpedantic)
endif()
install(TARGETS castrel_rksl EXPORT CastrelEngineTargets)
install(TARGETS rkslc RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(FILES src/rksl/rksl.hpp DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/castrel")

# The tools that pack assets share this code. Without libsndfile, they cannot write Ogg Vorbis.
pkg_check_modules(CASTREL_SNDFILE IMPORTED_TARGET sndfile)
find_package(Threads REQUIRED)
add_library(castrel_packing STATIC tools/convert.cpp src/graphics/blocks.cpp
    src/runtime/images.cpp src/runtime/aseprite.cpp src/runtime/files.cpp)
target_compile_features(castrel_packing PUBLIC cxx_std_20)
target_link_libraries(castrel_packing PUBLIC castrel_rksl SDL3::SDL3 nlohmann_json::nlohmann_json
    PRIVATE PNG::PNG ZLIB::ZLIB JPEG::JPEG OpenGL::GL Threads::Threads)
if(CASTREL_SNDFILE_FOUND)
    target_compile_definitions(castrel_packing PRIVATE CASTREL_SNDFILE)
    target_link_libraries(castrel_packing PRIVATE PkgConfig::CASTREL_SNDFILE)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(castrel_packing PRIVATE -Wall -Wextra -Wpedantic)
endif()

# `rook --target android` starts this tool, which sits beside the CLI in the SDK.
add_executable(castrel_android tools/android/main.cpp)
target_compile_features(castrel_android PRIVATE cxx_std_20)
include(GNUInstallDirs)
file(RELATIVE_PATH castrel_android_data "${CMAKE_INSTALL_FULL_BINDIR}"
    "${CMAKE_INSTALL_FULL_DATADIR}/castrel/android")
target_compile_options(castrel_android PRIVATE -Wall -Wextra -Wpedantic)
target_compile_definitions(castrel_android PRIVATE CASTREL_VERSION="${PROJECT_VERSION}"
    CASTREL_ANDROID_MIN=28 CASTREL_ANDROID_TARGET=36
    CASTREL_ANDROID_DATA="${castrel_android_data}")
target_link_libraries(castrel_android PRIVATE castrel_packing)
set_target_properties(castrel_android PROPERTIES OUTPUT_NAME rook-platform-android
    RUNTIME_OUTPUT_DIRECTORY "${ROOK_PLATFORM_TOOLS}")
install(TARGETS castrel_android RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
set(CASTREL_ANDROID_RUNTIME "" CACHE PATH "Output of tools/android-runtime.sh to include in the SDK")
if(CASTREL_ANDROID_RUNTIME)
    install(DIRECTORY "${CASTREL_ANDROID_RUNTIME}/" DESTINATION "${CMAKE_INSTALL_DATADIR}/castrel/android")
endif()

# `rook --target web` packs games with a prebuilt browser runtime.
add_executable(castrel_web_tool tools/web/main.cpp)
target_compile_features(castrel_web_tool PRIVATE cxx_std_20)
target_compile_options(castrel_web_tool PRIVATE -Wall -Wextra -Wpedantic)
file(RELATIVE_PATH castrel_web_data "${CMAKE_INSTALL_FULL_BINDIR}"
    "${CMAKE_INSTALL_FULL_DATADIR}/castrel/web")
target_compile_definitions(castrel_web_tool PRIVATE CASTREL_VERSION="${PROJECT_VERSION}"
    CASTREL_WEB_DATA="${castrel_web_data}")
target_link_libraries(castrel_web_tool PRIVATE castrel_packing Threads::Threads)
if(WIN32)
    target_link_libraries(castrel_web_tool PRIVATE ws2_32)
endif()
set_target_properties(castrel_web_tool PROPERTIES OUTPUT_NAME rook-platform-web
    RUNTIME_OUTPUT_DIRECTORY "${ROOK_PLATFORM_TOOLS}")
install(TARGETS castrel_web_tool RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
set(CASTREL_WEB_RUNTIME "" CACHE PATH "Output of tools/web-runtime.sh to include in the SDK")
if(CASTREL_WEB_RUNTIME)
    install(DIRECTORY "${CASTREL_WEB_RUNTIME}/" DESTINATION "${CMAKE_INSTALL_DATADIR}/castrel/web")
endif()

# `rook bundle` starts this tool to put the assets into one file.
add_executable(castrel_pack tools/pack/main.cpp)
target_compile_features(castrel_pack PRIVATE cxx_std_20)
target_compile_options(castrel_pack PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(castrel_pack PRIVATE castrel_packing)
set_target_properties(castrel_pack PROPERTIES OUTPUT_NAME rook-pack
    RUNTIME_OUTPUT_DIRECTORY "${ROOK_PLATFORM_TOOLS}")
install(TARGETS castrel_pack RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
