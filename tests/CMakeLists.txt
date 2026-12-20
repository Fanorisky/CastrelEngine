find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
function(add_graphics_test name file)
    find_program(XVFB_RUN xvfb-run)
    find_program(XAUTH xauth)
    if(XVFB_RUN AND XAUTH)
        set(display_command "${XVFB_RUN}" -a)
        set(video x11)
    else()
        set(video offscreen)
    endif()
    add_test(NAME ${name} COMMAND ${display_command} ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/${file} $<TARGET_FILE:rook> $<TARGET_FILE:castlevm>)
    set_tests_properties(${name} PROPERTIES TIMEOUT 300 RESOURCE_LOCK castrel_gl
        ENVIRONMENT "SDL_VIDEODRIVER=${video};SDL_AUDIODRIVER=dummy;LIBGL_ALWAYS_SOFTWARE=1;LP_NUM_THREADS=2")
endfunction()
add_graphics_test(opengl opengl.py)
foreach(suite template game relay graphics)
    add_test(NAME ${suite} COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/integration.py
        ${suite} $<TARGET_FILE:rook> $<TARGET_FILE:castlevm>)
    set_tests_properties(${suite} PROPERTIES TIMEOUT 300
        ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")
endforeach()

foreach(name events tasks operators)
    add_test(NAME syntax_${name} COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/cases.py
        $<TARGET_FILE:rook> $<TARGET_FILE:castlevm> ${name})
    set_tests_properties(syntax_${name} PROPERTIES TIMEOUT 180)
endforeach()

add_test(NAME documentation COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/documentation.py $<TARGET_FILE:rook>)
set_tests_properties(documentation PROPERTIES TIMEOUT 120)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CASTREL_SANITIZE)
    add_test(NAME sdk_distribution COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/distribution.sh"
        "${PROJECT_BINARY_DIR}" "${Python3_EXECUTABLE}")
    set_tests_properties(sdk_distribution PROPERTIES TIMEOUT 240)
endif()
