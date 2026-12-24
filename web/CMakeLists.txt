cmake_minimum_required(VERSION 3.20)
project(CastrelWeb VERSION 1.1.0 LANGUAGES C CXX)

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

set(CASTREL_WEB_GAME_RBC "" CACHE FILEPATH "Compiled Rook bytecode (.rbc) to bundle")
if(NOT CASTREL_WEB_GAME_RBC OR NOT EXISTS "${CASTREL_WEB_GAME_RBC}")
    message(FATAL_ERROR "Set -DCASTREL_WEB_GAME_RBC=/path/to/game.rbc")
endif()

set(CASTREL_WEB_ASSETS_DIR "" CACHE PATH "Optional game assets directory to preload at /game/assets")

set(CASTREL_EMSCRIPTEN_PORTS
    -sUSE_SDL=3
    -sUSE_LIBPNG=1
    -sUSE_LIBJPEG=1
    -sUSE_FREETYPE=1
    -sUSE_ZLIB=1
    -sUSE_OGG=1
    -sUSE_VORBIS=1
)

# Exceptions compiled to JavaScript route every call in a try block through the host.
# The legacy encoding is the one every browser with WebGL2 and Wasm exceptions accepts.
add_compile_options(-fwasm-exceptions ${CASTREL_EMSCRIPTEN_PORTS})

add_library(castrel_platform STATIC
    "${CASTREL_ROOT}/src/runtime/platform.cpp"
    "${CASTREL_ROOT}/src/runtime/input.cpp"
    "${CASTREL_ROOT}/src/runtime/audio.cpp"
    "${CASTREL_ROOT}/src/runtime/documents.cpp"
    "${CASTREL_ROOT}/src/runtime/text.cpp"
    "${CASTREL_ROOT}/src/runtime/images.cpp"
    "${CASTREL_ROOT}/src/runtime/assets.cpp"
    "${CASTREL_ROOT}/src/graphics/gl.cpp"
    "${CASTREL_ROOT}/src/graphics/canvas.cpp"
    "${CASTREL_ROOT}/src/graphics/effects.cpp"
    "${CASTREL_ROOT}/src/graphics/geometry.cpp"
    "${CASTREL_ROOT}/src/graphics/gltf.cpp"
    "${CASTREL_ROOT}/src/graphics/scene.cpp"
    "${CASTREL_ROOT}/src/graphics/pipeline.cpp"
)
add_library(CastrelEngine::castrel_platform ALIAS castrel_platform)
target_compile_features(castrel_platform PUBLIC cxx_std_20)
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

set(CASTREL_WEB_LINK_FLAGS
    -fwasm-exceptions
    ${CASTREL_EMSCRIPTEN_PORTS}
    -sMIN_WEBGL_VERSION=2
    -sMAX_WEBGL_VERSION=2
    -sALLOW_MEMORY_GROWTH=1
    -sINITIAL_MEMORY=67108864
    -sSTACK_SIZE=2097152
    -sFORCE_FILESYSTEM=1
    "-sEXPORTED_RUNTIME_METHODS=['ccall','cwrap']"
    "SHELL:--preload-file ${CASTREL_WEB_GAME_RBC}@/game/game.rbc"
)

if(CASTREL_WEB_ASSETS_DIR AND EXISTS "${CASTREL_WEB_ASSETS_DIR}")
    list(APPEND CASTREL_WEB_LINK_FLAGS
        "SHELL:--preload-file ${CASTREL_WEB_ASSETS_DIR}@/game/assets"
    )
endif()

set(CASTREL_PLUGIN_DIR "" CACHE PATH "Trusted static components staged by rook stage-plugins")
if(CASTREL_PLUGIN_DIR)
    add_subdirectory("${CASTREL_PLUGIN_DIR}" "${CMAKE_BINARY_DIR}/rook-components")
endif()

# The game loop blocks in present(). Browsers with JavaScript Promise Integration can
# suspend it directly. Others load a build instrumented by Asyncify, which is larger
# and slower. shell.html picks one of them.
add_library(castrel_web_main OBJECT main.cpp)
target_link_libraries(castrel_web_main PRIVATE CastleVM::castle)
if(CASTREL_PLUGIN_DIR)
    target_link_libraries(castrel_web_main PRIVATE rook_components)
endif()
function(castrel_web_variant target name)
    add_executable(${target})
    target_link_libraries(${target} PRIVATE castrel_web_main CastleVM::castle)
    if(CASTREL_PLUGIN_DIR)
        target_link_libraries(${target} PRIVATE rook_components)
    endif()
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME "${name}"
        SUFFIX ".js"
        LINKER_LANGUAGE CXX
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/dist"
    )
    target_link_options(${target} PRIVATE ${CASTREL_WEB_LINK_FLAGS} ${ARGN})
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${CASTREL_WEB_GAME_RBC}")
endfunction()
castrel_web_variant(castrel_web_jspi index -sJSPI)
castrel_web_variant(castrel_web_asyncify index.compat -sASYNCIFY -sASYNCIFY_STACK_SIZE=262144)

add_custom_target(castrel_web ALL
    # Both variants preload the same files.
    COMMAND "${CMAKE_COMMAND}" -E rm -f "${CMAKE_BINARY_DIR}/dist/index.compat.data"
    COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_CURRENT_SOURCE_DIR}/shell.html"
        "${CMAKE_BINARY_DIR}/dist/index.html"
)
add_dependencies(castrel_web castrel_web_jspi castrel_web_asyncify)
