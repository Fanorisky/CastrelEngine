find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
set(CASTREL_TEST_VIDEO_DRIVER "auto" CACHE STRING "SDL driver for graphics tests")
set_property(CACHE CASTREL_TEST_VIDEO_DRIVER PROPERTY STRINGS auto offscreen x11)
set(video "${CASTREL_TEST_VIDEO_DRIVER}")
if(NOT video MATCHES "^(auto|offscreen|x11)$")
    message(FATAL_ERROR "CASTREL_TEST_VIDEO_DRIVER must be auto, offscreen or x11")
endif()
if(NOT video STREQUAL "offscreen")
    find_program(XVFB_RUN xvfb-run)
    find_program(XAUTH xauth)
    if(video STREQUAL "auto")
        if(XVFB_RUN AND XAUTH AND NOT CASTREL_SANITIZE)
            set(video x11)
        else()
            set(video offscreen)
        endif()
    endif()
endif()
if(video STREQUAL "x11")
    if(NOT XVFB_RUN OR NOT XAUTH)
        message(FATAL_ERROR "x11 tests require xvfb-run and xauth")
    endif()
    set(display_command "${XVFB_RUN}" -a)
endif()
message(STATUS "Castrel graphics tests use SDL video driver: ${video}")

set(mesa "LIBGL_ALWAYS_SOFTWARE=1")
if(video STREQUAL "offscreen" AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # SDL picks an EGL device. Mesa refuses that device with LIBGL_ALWAYS_SOFTWARE=1.
    set(mesa "LIBGL_ALWAYS_SOFTWARE=0;GALLIUM_DRIVER=llvmpipe")
endif()

function(retain_mesa name)
    if(CASTREL_SANITIZE AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
        # Retain Mesa's EGL globals until LeakSanitizer inspects them. SDL
        # normally unloads the driver when the last context closes.
        set(preload "libEGL.so.1:libEGL_mesa.so.0")
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            execute_process(COMMAND ${CMAKE_CXX_COMPILER} -print-file-name=libasan.so
                OUTPUT_VARIABLE asan OUTPUT_STRIP_TRAILING_WHITESPACE)
            set(preload "${asan}:${preload}")
        endif()
        set_property(TEST ${name} APPEND PROPERTY ENVIRONMENT "LD_PRELOAD=${preload}")
    endif()
endfunction()
function(add_graphics_test name file)
    add_test(NAME ${name} COMMAND ${display_command} ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/${file} $<TARGET_FILE:rook> $<TARGET_FILE:castlevm> ${ARGN})
    set_tests_properties(${name} PROPERTIES TIMEOUT 600 RESOURCE_LOCK castrel_gl
        ENVIRONMENT "SDL_VIDEO_DRIVER=${video};SDL_AUDIO_DRIVER=dummy;${mesa};LP_NUM_THREADS=2")
    retain_mesa(${name})
endfunction()
add_graphics_test(opengl opengl.py)
add_graphics_test(render_api render_api.py basics)
add_graphics_test(render_effects render_api.py effects)
add_graphics_test(render_ui render_api.py ui)
add_graphics_test(gltf_api gltf.py)
add_graphics_test(animation animation.py)
add_graphics_test(spritebake spritebake.py)
add_graphics_test(world_api world.py)
add_graphics_test(textures textures.py)
add_graphics_test(effects_api effects.py)
add_graphics_test(embed embed.py)
add_graphics_test(monitor monitor.py)
add_graphics_test(shader shader.py $<TARGET_FILE:rkslc>)
add_test(NAME plugin_physics COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/physics.py $<TARGET_FILE:rook>)
set_tests_properties(plugin_physics PROPERTIES TIMEOUT 1200
    ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")

add_test(NAME chess COMMAND $<TARGET_FILE:rook> test
    ${PROJECT_SOURCE_DIR}/examples/chess/tests/chess.rk --limit 2000000000)
set_tests_properties(chess PROPERTIES TIMEOUT 120)

add_executable(geometry_tests geometry.cpp)
target_include_directories(geometry_tests PRIVATE ../src/graphics)
target_link_libraries(geometry_tests PRIVATE CastrelEngine::castrel_platform)
add_test(NAME geometry COMMAND geometry_tests)

add_executable(pack_tests pack.cpp)
target_include_directories(pack_tests PRIVATE ../src/runtime)
add_test(NAME pack_checksum COMMAND pack_tests)
add_executable(input_tests input.cpp)
target_include_directories(input_tests PRIVATE ../src/runtime)
target_link_libraries(input_tests PRIVATE CastrelEngine::castrel_platform rook_compiler SDL3::SDL3)
add_test(NAME controller COMMAND input_tests)
set_tests_properties(controller PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy")

if(NOT ANDROID AND NOT EMSCRIPTEN)
    add_executable(embed_tests embed.cpp)
    target_include_directories(embed_tests PRIVATE ../src/runtime)
    target_link_libraries(embed_tests PRIVATE CastrelEngine::castrel_platform SDL3::SDL3)
    add_test(NAME embed_order COMMAND embed_tests)
endif()

add_executable(viewport_tests viewport.cpp)
target_include_directories(viewport_tests PRIVATE ../src/graphics ../src/runtime)
target_link_libraries(viewport_tests PRIVATE CastrelEngine::castrel_platform SDL3::SDL3 OpenGL::GL)
add_test(NAME viewport COMMAND ${display_command} $<TARGET_FILE:viewport_tests>)
set_tests_properties(viewport PROPERTIES TIMEOUT 60 RESOURCE_LOCK castrel_gl
    ENVIRONMENT "SDL_VIDEO_DRIVER=${video};${mesa};LP_NUM_THREADS=2")
retain_mesa(viewport)

add_executable(asset_tests assets.cpp)
target_include_directories(asset_tests PRIVATE ../src/runtime "${vm_root}/include")
target_link_libraries(asset_tests PRIVATE CastrelEngine::castrel_platform SDL3::SDL3
    nlohmann_json::nlohmann_json)
add_test(NAME aseprite COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/aseprite.py $<TARGET_FILE:rook>)
set_tests_properties(aseprite PROPERTIES TIMEOUT 300 ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")
add_test(NAME asset_reload COMMAND asset_tests)

add_executable(mixer_tests audio.cpp)
target_include_directories(mixer_tests PRIVATE ../src/runtime)
target_link_libraries(mixer_tests PRIVATE CastrelEngine::castrel_platform)
add_test(NAME mixer COMMAND mixer_tests ${CMAKE_CURRENT_SOURCE_DIR}/../examples/shared/chime.wav)

# Compare both audio decoders, whichever one the engine uses.
pkg_check_modules(SNDFILE QUIET IMPORTED_TARGET sndfile)
pkg_check_modules(VORBISFILE QUIET IMPORTED_TARGET vorbisfile)
if(SNDFILE_FOUND AND VORBISFILE_FOUND)
    add_executable(decoder_tests decoder.cpp ../src/runtime/decoder_sndfile.cpp
        ../src/runtime/decoder_vorbisfile.cpp ../src/runtime/files.cpp)
    target_include_directories(decoder_tests PRIVATE ../src/runtime)
    target_link_libraries(decoder_tests PRIVATE PkgConfig::SNDFILE PkgConfig::VORBISFILE SDL3::SDL3
        nlohmann_json::nlohmann_json)
    add_test(NAME decoder COMMAND decoder_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/../examples/shared/chime.wav
        ${CMAKE_CURRENT_SOURCE_DIR}/cases/tone.ogg)
    set_tests_properties(decoder PROPERTIES TIMEOUT 300)
else()
    message(STATUS "Audio decoder comparison needs libsndfile and libvorbisfile")
endif()

if(UNIX)
    add_test(NAME platforms COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/platforms.sh
        $<TARGET_FILE:rook> linux)
    set_tests_properties(platforms PROPERTIES TIMEOUT 120
        ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")
endif()
foreach(suite template game bundles graphics display input_api audio asset_watch page_package page_watch page_inspect page_errors page_data ui_parts tables generated packs convert panel)
    add_test(NAME ${suite} COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/integration.py
        ${suite} $<TARGET_FILE:rook> $<TARGET_FILE:castlevm>)
    set_tests_properties(${suite} PROPERTIES TIMEOUT 600
        ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy;CASTREL_TEST_DRIVER=${video}")
endforeach()
# This one also draws with OpenGL.
set_property(TEST panel PROPERTY RESOURCE_LOCK castrel_gl)
set_property(TEST panel APPEND PROPERTY ENVIRONMENT "${mesa}")
retain_mesa(panel)

foreach(name events tasks operators lifecycle ui_layout tree save motion api_expansion typing shader_problems)
    add_test(NAME syntax_${name} COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/cases.py
        $<TARGET_FILE:rook> $<TARGET_FILE:castlevm> ${name})
    set_tests_properties(syntax_${name} PROPERTIES TIMEOUT 180)
endforeach()

if(UNIX)
    add_test(NAME android_tool COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/android.py $<TARGET_FILE:castrel_android>)
    add_test(NAME web_tool COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/web.py $<TARGET_FILE:castrel_web_tool>)
endif()

add_test(NAME documentation COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/documentation.py $<TARGET_FILE:rook>)
set_tests_properties(documentation PROPERTIES TIMEOUT 120)
add_test(NAME site_guides COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/site_guides.py $<TARGET_FILE:rook>)
set_tests_properties(site_guides PROPERTIES TIMEOUT 120)

add_test(NAME extension_contract COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/extension_contract.py
    ${PROJECT_SOURCE_DIR}/lib ${PROJECT_SOURCE_DIR}/src/runtime/extensions.inc)
add_test(NAME extension_contract_checker COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/extension_contract_test.py)

if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$" AND NOT CASTREL_SANITIZE)
    get_target_property(rook_directory rook SOURCE_DIR)
    add_test(NAME installer COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/installer.py
        "${rook_directory}" "${PROJECT_BINARY_DIR}")
    set_tests_properties(installer PROPERTIES TIMEOUT 300 RESOURCE_LOCK castrel_install)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CASTREL_SANITIZE)
    add_test(NAME sdk_distribution COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/distribution.sh"
        "${PROJECT_BINARY_DIR}" "${Python3_EXECUTABLE}")
    set_tests_properties(sdk_distribution PROPERTIES TIMEOUT 600 RESOURCE_LOCK castrel_install)
endif()
