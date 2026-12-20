# Sets TOOLKIT_DIR to the copy of the submodule with patches/xboxrecomp/ applied, which
# tools/toolkit.py makes for the translator and the game libraries as well.
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(TOOLKIT_DIR "${CMAKE_SOURCE_DIR}/build/toolkit")
file(GLOB toolkit_patches CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/patches/xboxrecomp/*.patch")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${toolkit_patches})
execute_process(COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tools/toolkit.py"
    OUTPUT_QUIET COMMAND_ERROR_IS_FATAL ANY)
