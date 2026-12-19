# Sets TOOLKIT_DIR to a copy of the submodule with patches/xboxrecomp/ applied.
# The copy is made again only when the submodule's commit or a patch changes.
find_package(Git REQUIRED)

set(TOOLKIT_DIR "${CMAKE_BINARY_DIR}/xboxrecomp-patched")
file(GLOB toolkit_patches CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/patches/xboxrecomp/*.patch")
execute_process(COMMAND ${GIT_EXECUTABLE} rev-parse HEAD
    WORKING_DIRECTORY "${XBOXRECOMP_DIR}" OUTPUT_VARIABLE toolkit_state)
foreach(patch ${toolkit_patches})
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${patch}")
    file(SHA256 "${patch}" hash)
    string(APPEND toolkit_state "${hash}\n")
endforeach()

set(stamp "${TOOLKIT_DIR}/.state")
set(made "")
if(EXISTS "${stamp}")
    file(READ "${stamp}" made)
endif()
if(NOT made STREQUAL toolkit_state)
    file(REMOVE_RECURSE "${TOOLKIT_DIR}")
    file(COPY "${XBOXRECOMP_DIR}/" DESTINATION "${TOOLKIT_DIR}"
        PATTERN ".git" EXCLUDE PATTERN "docs" EXCLUDE PATTERN "__pycache__" EXCLUDE)
    foreach(patch ${toolkit_patches})
        # The ceiling keeps git from taking the copy for a part of this repository,
        # where it would skip the files without a word.
        execute_process(
            COMMAND ${CMAKE_COMMAND} -E env "GIT_CEILING_DIRECTORIES=${CMAKE_BINARY_DIR}"
                ${GIT_EXECUTABLE} apply --ignore-whitespace --verbose "${patch}"
            WORKING_DIRECTORY "${TOOLKIT_DIR}" RESULT_VARIABLE failed ERROR_VARIABLE output)
        if(failed OR NOT output MATCHES "Applied patch")
            message(FATAL_ERROR "${patch} does not apply to the toolkit:\n${output}")
        endif()
    endforeach()
    file(WRITE "${stamp}" "${toolkit_state}")
endif()
