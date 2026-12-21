find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
function(add_graphics_test name file)
    find_program(XVFB_RUN xvfb-run)
    find_program(XAUTH xauth)
    if(XVFB_RUN AND XAUTH AND NOT CASTREL_SANITIZE)
        set(display_command "${XVFB_RUN}" -a)
        set(video x11)
    else()
        set(video offscreen)
    endif()
    add_test(NAME ${name} COMMAND ${display_command} ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/${file} $<TARGET_FILE:rook> $<TARGET_FILE:castlevm> ${ARGN})
    set_tests_properties(${name} PROPERTIES TIMEOUT 600 RESOURCE_LOCK castrel_gl
        ENVIRONMENT "SDL_VIDEODRIVER=${video};SDL_AUDIODRIVER=dummy;LIBGL_ALWAYS_SOFTWARE=1;LP_NUM_THREADS=2")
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
add_graphics_test(opengl opengl.py)
add_graphics_test(render_api render_api.py)
add_graphics_test(gltf_api gltf.py)
add_graphics_test(world_api world.py)
add_graphics_test(effects_api effects.py)
add_graphics_test(workshop_demo demos.py workshop)
add_graphics_test(gltf_gallery demos.py gallery)

add_executable(geometry_tests geometry.cpp)
target_include_directories(geometry_tests PRIVATE ../src/graphics)
target_link_libraries(geometry_tests PRIVATE CastrelEngine::castrel_platform)
add_test(NAME geometry COMMAND geometry_tests)

add_executable(input_tests input.cpp)
target_include_directories(input_tests PRIVATE ../src/runtime)
target_link_libraries(input_tests PRIVATE CastrelEngine::castrel_platform SDL3::SDL3)
add_test(NAME controller COMMAND input_tests)
set_tests_properties(controller PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")

add_executable(asset_tests assets.cpp)
target_include_directories(asset_tests PRIVATE ../src/runtime)
target_link_libraries(asset_tests PRIVATE CastrelEngine::castrel_platform SDL3::SDL3)
add_test(NAME asset_reload COMMAND asset_tests)

add_executable(mixer_tests audio.cpp)
target_include_directories(mixer_tests PRIVATE ../src/runtime)
target_link_libraries(mixer_tests PRIVATE CastrelEngine::castrel_platform)
add_test(NAME mixer COMMAND mixer_tests ${CMAKE_CURRENT_SOURCE_DIR}/../examples/moonkeep/assets/chime.wav)

foreach(suite template game relay graphics input_api audio)
    add_test(NAME ${suite} COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/integration.py
        ${suite} $<TARGET_FILE:rook> $<TARGET_FILE:castlevm>)
    set_tests_properties(${suite} PROPERTIES TIMEOUT 300
        ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")
endforeach()

foreach(name events tasks operators lifecycle save motion api_expansion)
    add_test(NAME syntax_${name} COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/cases.py
        $<TARGET_FILE:rook> $<TARGET_FILE:castlevm> ${name})
    set_tests_properties(syntax_${name} PROPERTIES TIMEOUT 180)
endforeach()

add_test(NAME documentation COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/documentation.py $<TARGET_FILE:rook>)
set_tests_properties(documentation PROPERTIES TIMEOUT 120)

add_test(NAME extension_contract COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/extension_contract.py
    ${PROJECT_SOURCE_DIR}/lib ${PROJECT_SOURCE_DIR}/src/runtime/extensions.inc)
add_test(NAME extension_contract_checker COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/extension_contract_test.py)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CASTREL_SANITIZE)
    add_test(NAME sdk_distribution COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/distribution.sh"
        "${PROJECT_BINARY_DIR}" "${Python3_EXECUTABLE}")
    set_tests_properties(sdk_distribution PROPERTIES TIMEOUT 600)
endif()
