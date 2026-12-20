find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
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
