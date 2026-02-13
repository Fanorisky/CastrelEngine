# Git checkouts and our standalone source package use the same nested layout.
# Keep host overrides explicit. A sibling checkout may target a different RBC.
function(castrel_dependency name override result)
    if(${override})
        get_filename_component(root "${${override}}" ABSOLUTE)
    else()
        get_filename_component(root "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../deps/RookLang" ABSOLUTE)
        if(name STREQUAL "CastleVM")
            set(root "${root}/deps/CastleVM")
        endif()
    endif()
    if(NOT EXISTS "${root}/CMakeLists.txt")
        message(FATAL_ERROR "Missing ${name} at ${root}. Run git submodule update --init --recursive, "
                            "use the complete source package, or set ${override}.")
    endif()
    message(STATUS "Using ${name} from ${root}")
    set(${result} "${root}" PARENT_SCOPE)
endfunction()
