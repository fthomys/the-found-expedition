# Applies PATCHES, a folder of .patch files, to the sources it is run in; what is applied already is left alone, as
# CMake runs this again when the folder changes: cmake -DPATCHES=... -DGIT=... -P ApplyPatches.cmake
file(GLOB patches "${PATCHES}/*.patch")
list(SORT patches)
# The ceiling keeps git from taking the download for a part of this repository.
get_filename_component(above "." ABSOLUTE)
get_filename_component(above "${above}" DIRECTORY)
set(ENV{GIT_CEILING_DIRECTORIES} "${above}")
foreach(patch IN LISTS patches)
    execute_process(COMMAND ${GIT} apply --reverse --check --ignore-whitespace "${patch}" RESULT_VARIABLE missing
        OUTPUT_QUIET ERROR_QUIET)
    if(missing)
        execute_process(COMMAND ${GIT} apply --ignore-whitespace "${patch}" COMMAND_ERROR_IS_FATAL ANY)
        message(STATUS "Applied ${patch}")
    endif()
endforeach()
