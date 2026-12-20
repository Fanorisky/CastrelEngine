cmake_minimum_required(VERSION 3.20)
project(CastrelWeb VERSION 0.3.0 LANGUAGES C CXX)

if(NOT EMSCRIPTEN)
    message(FATAL_ERROR "Configure CastrelEngine/web with Emscripten (emcmake cmake ...)")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(CASTREL_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)

set(CASTREL_CASTLEVM_SOURCE "" CACHE PATH "Path to CastleVM source checkout")
include("${CASTREL_ROOT}/cmake/SourceDependency.cmake")
castrel_dependency(CastleVM CASTREL_CASTLEVM_SOURCE castle_source)

set(CASTREL_NLOHMANN_JSON_DIR "" CACHE PATH "Directory containing nlohmann/json.hpp (the nlohmann folder itself)")
if(NOT CASTREL_NLOHMANN_JSON_DIR)
    if(EXISTS "/usr/include/nlohmann/json.hpp")
        set(CASTREL_NLOHMANN_JSON_DIR "/usr/include/nlohmann")
    elseif(EXISTS "/usr/local/include/nlohmann/json.hpp")
        set(CASTREL_NLOHMANN_JSON_DIR "/usr/local/include/nlohmann")
    else()
        message(FATAL_ERROR "Set -DCASTREL_NLOHMANN_JSON_DIR=/path/to/nlohmann")
    endif()
endif()
# Stage only the header-only nlohmann directory inside the build tree so host /usr/include
# is never added to Emscripten's include search path.
set(CASTREL_STAGED_INCLUDES "${CMAKE_BINARY_DIR}/staged-include")
file(MAKE_DIRECTORY "${CASTREL_STAGED_INCLUDES}")
file(CREATE_LINK "${CASTREL_NLOHMANN_JSON_DIR}" "${CASTREL_STAGED_INCLUDES}/nlohmann" SYMBOLIC)

set(CASTREL_EMSCRIPTEN_PORTS
    -sUSE_SDL=3
    -sUSE_LIBPNG=1
    -sUSE_LIBJPEG=1
    -sUSE_FREETYPE=1
    -sUSE_ZLIB=1
    -sUSE_OGG=1
    -sUSE_VORBIS=1
)

# Emulated exceptions call every function in a try block through JavaScript.
add_compile_options(-fwasm-exceptions ${CASTREL_EMSCRIPTEN_PORTS})

add_library(castrel_platform STATIC
    "${CASTREL_ROOT}/src/runtime/platform.cpp"
    "${CASTREL_ROOT}/src/runtime/input.cpp"
    "${CASTREL_ROOT}/src/runtime/audio.cpp"
    "${CASTREL_ROOT}/src/runtime/documents.cpp"
    "${CASTREL_ROOT}/src/runtime/embed.cpp"
    "${CASTREL_ROOT}/src/runtime/files.cpp"
    "${CASTREL_ROOT}/src/runtime/panel.cpp"
    "${CASTREL_ROOT}/src/runtime/monitor.cpp"
    "${CASTREL_ROOT}/src/runtime/report.cpp"
    "${CASTREL_ROOT}/src/runtime/text.cpp"
    "${CASTREL_ROOT}/src/runtime/aseprite.cpp"
    "${CASTREL_ROOT}/src/runtime/images.cpp"
    "${CASTREL_ROOT}/src/runtime/assets.cpp"
    "${CASTREL_ROOT}/src/graphics/gauge.cpp"
    "${CASTREL_ROOT}/src/graphics/gl.cpp"
    "${CASTREL_ROOT}/src/graphics/canvas.cpp"
    "${CASTREL_ROOT}/src/graphics/shapes.cpp"
    "${CASTREL_ROOT}/src/graphics/effects.cpp"
    "${CASTREL_ROOT}/src/graphics/geometry.cpp"
    "${CASTREL_ROOT}/src/graphics/animation.cpp"
    "${CASTREL_ROOT}/src/graphics/gltf.cpp"
    "${CASTREL_ROOT}/src/graphics/scene.cpp"
    "${CASTREL_ROOT}/src/graphics/rig.cpp"
    "${CASTREL_ROOT}/src/graphics/world.cpp"
    "${CASTREL_ROOT}/src/graphics/blocks.cpp"
    "${CASTREL_ROOT}/src/graphics/collide.cpp"
    "${CASTREL_ROOT}/src/graphics/layers.cpp"
    "${CASTREL_ROOT}/src/graphics/clouds.cpp"
    "${CASTREL_ROOT}/src/graphics/film.cpp" "${CASTREL_ROOT}/src/graphics/surroundings.cpp"
    "${CASTREL_ROOT}/src/graphics/pipeline.cpp"
    "${CASTREL_ROOT}/src/graphics/compute.cpp"
    "${CASTREL_ROOT}/src/graphics/shading.cpp"
    "${CASTREL_ROOT}/src/rksl/parse.cpp"
    "${CASTREL_ROOT}/src/rksl/check.cpp"
    "${CASTREL_ROOT}/src/rksl/evaluate.cpp"
    "${CASTREL_ROOT}/src/rksl/library.cpp"
    "${CASTREL_ROOT}/src/rksl/optimize.cpp"
    "${CASTREL_ROOT}/src/rksl/emit.cpp"
    "${CASTREL_ROOT}/src/rksl/artifact.cpp"
)
add_library(CastrelEngine::castrel_platform ALIAS castrel_platform)
target_compile_features(castrel_platform PUBLIC cxx_std_20)
file(STRINGS "${CASTREL_ROOT}/CMakeLists.txt" castrel_version REGEX "^project\\(CastrelEngine VERSION")
string(REGEX MATCH "[0-9.]+" castrel_version "${castrel_version}")
set_source_files_properties("${CASTREL_ROOT}/src/runtime/monitor.cpp" PROPERTIES
    COMPILE_DEFINITIONS CASTREL_VERSION="${castrel_version}")
target_include_directories(castrel_platform PRIVATE
    "${CASTREL_ROOT}/extensions/frame/native"
    "${castle_source}/include"
    "${CASTREL_STAGED_INCLUDES}"
)
target_compile_options(castrel_platform PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
install(TARGETS castrel_platform EXPORT CastrelWebTargets)
install(EXPORT CastrelWebTargets NAMESPACE CastrelEngine:: DESTINATION share/castrel-web)

set(CASTLEVM_PLATFORM_TARGET castrel_platform)
set(CASTLEVM_PLATFORM_PACKAGE CastrelEngine)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
add_subdirectory("${castle_source}" "${CMAKE_BINARY_DIR}/castle" EXCLUDE_FROM_ALL)

set(CASTREL_PLUGIN_DIR "" CACHE PATH "Trusted static components staged by rook stage-plugins")
if(CASTREL_PLUGIN_DIR)
    add_subdirectory("${CASTREL_PLUGIN_DIR}" "${CMAKE_BINARY_DIR}/rook-components")
endif()
set(CASTREL_WEB_NATIVE_SOURCE "" CACHE FILEPATH "Rook program emitted as C11 to link instead of the VM")

function(castrel_web_link target scope)
    if(CASTREL_WEB_NATIVE_SOURCE)
        target_link_libraries(${target} ${scope} CastleVM::castle_runtime)
    else()
        target_link_libraries(${target} ${scope} CastleVM::castle)
    endif()
    if(CASTREL_PLUGIN_DIR)
        target_link_libraries(${target} ${scope} rook_components)
    endif()
endfunction()

add_library(castrel_web_main OBJECT main.cpp)
castrel_web_link(castrel_web_main PRIVATE)
if(CASTREL_WEB_NATIVE_SOURCE)
    target_sources(castrel_web_main PRIVATE "${CASTREL_WEB_NATIVE_SOURCE}")
    target_compile_definitions(castrel_web_main PRIVATE ROOK_EMBEDDED)
    target_compile_features(castrel_web_main PRIVATE c_std_11)
    target_compile_options(castrel_web_main PRIVATE -ffp-contract=off)
endif()

set(CASTREL_WEB_LINK_FLAGS
    -fwasm-exceptions
    ${CASTREL_EMSCRIPTEN_PORTS}
    -sMIN_WEBGL_VERSION=2
    -sMAX_WEBGL_VERSION=2
    -sALLOW_MEMORY_GROWTH=1
    -sINITIAL_MEMORY=67108864
    -sSTACK_SIZE=2097152
    -sFORCE_FILESYSTEM=1
    -lidbfs.js
    "-sEXPORTED_RUNTIME_METHODS=['ccall','cwrap']"
    "-sDEFAULT_LIBRARY_FUNCS_TO_INCLUDE=['$addRunDependency','$removeRunDependency']"
    "SHELL:--pre-js ${CMAKE_CURRENT_SOURCE_DIR}/loader.js"
)

# The game loop blocks in present(). Browsers with JavaScript Promise Integration suspend it
# directly. The others get a build instrumented by Asyncify, which is larger and slower.
# shell.html picks one of them.
function(castrel_web_variant target name)
    add_executable(${target})
    target_link_libraries(${target} PRIVATE castrel_web_main)
    castrel_web_link(${target} PRIVATE)
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME "${name}"
        SUFFIX ".js"
        LINKER_LANGUAGE CXX
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/dist"
    )
    target_link_options(${target} PRIVATE ${CASTREL_WEB_LINK_FLAGS} ${ARGN})
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/loader.js")
endfunction()
castrel_web_variant(castrel_web_jspi index -sJSPI)
# Drawing never waits, so it does not need the instrumentation.
castrel_web_variant(castrel_web_asyncify index.compat -sASYNCIFY -sASYNCIFY_STACK_SIZE=262144
    "-sASYNCIFY_REMOVE=['castrel::*','rook_castrelParticles*','rook_castrelSprite','rook_castrelPush','rook_castrelPop','rook_castrelTile*','rook_castrelRect']")

add_custom_target(castrel_web ALL
    COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_CURRENT_SOURCE_DIR}/shell.html"
        "${CMAKE_BINARY_DIR}/dist/index.html"
)
add_dependencies(castrel_web castrel_web_jspi castrel_web_asyncify)
