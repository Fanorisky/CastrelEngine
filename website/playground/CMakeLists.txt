cmake_minimum_required(VERSION 3.20)
project(CastrelPlayground LANGUAGES C CXX)

if(NOT EMSCRIPTEN)
    message(FATAL_ERROR "Configure this project with emcmake cmake")
endif()

set(CASTREL_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." CACHE PATH "Castrel Engine checkout")
get_filename_component(engine "${CASTREL_ROOT}" ABSOLUTE)
set(rook "${engine}/deps/RookLang")
# Only these headers may come from the host, so they get a directory of their own.
find_package(nlohmann_json 3.9 REQUIRED PATHS /usr /usr/local NO_CMAKE_FIND_ROOT_PATH)
find_path(json nlohmann/json.hpp PATHS /usr/include /usr/local/include REQUIRED NO_CMAKE_FIND_ROOT_PATH)
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/include")
file(CREATE_LINK "${json}/nlohmann" "${CMAKE_BINARY_DIR}/include/nlohmann" SYMBOLIC)
add_compile_options(-fwasm-exceptions)
add_link_options(-fwasm-exceptions)
add_subdirectory("${rook}" rook EXCLUDE_FROM_ALL)

add_executable(compiler main.cpp
    "${rook}/src/cli/assets.cpp"
    "${rook}/src/cli/lsp.cpp"
    "${rook}/src/cli/members.cpp"
    "${engine}/src/rksl/parse.cpp"
    "${engine}/src/rksl/check.cpp"
    "${engine}/src/rksl/evaluate.cpp"
    "${engine}/src/rksl/library.cpp"
    "${engine}/src/rksl/optimize.cpp"
    "${engine}/src/rksl/emit.cpp"
    "${engine}/src/rksl/artifact.cpp")
target_compile_features(compiler PRIVATE cxx_std_20)
target_compile_definitions(compiler PRIVATE ROOK_VERSION="playground")
target_include_directories(compiler PRIVATE "${engine}/src" "${rook}/src" "${CMAKE_BINARY_DIR}/include")
target_link_libraries(compiler PRIVATE rook_compiler)
target_link_options(compiler PRIVATE
    -Oz
    --bind
    --no-entry
    -sENVIRONMENT=worker,node
    -sMODULARIZE
    -sEXPORT_NAME=createCompiler
    -sINITIAL_MEMORY=48MB
    -sALLOW_MEMORY_GROWTH
    -sMAXIMUM_MEMORY=512MB
    -sSTACK_SIZE=16MB
    -sFORCE_FILESYSTEM
    -sEXPORTED_RUNTIME_METHODS=FS
    "SHELL:--embed-file ${rook}/lib@/lib"
    "SHELL:--embed-file ${engine}/lib@/lib")
file(GLOB_RECURSE modules CONFIGURE_DEPENDS "${rook}/lib/*.rook" "${engine}/lib/*.rook")
set_property(TARGET compiler PROPERTY LINK_DEPENDS "${modules}")
