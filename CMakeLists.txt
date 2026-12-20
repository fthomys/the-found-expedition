cmake_minimum_required(VERSION 3.28)
project(found_expedition C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(RECOMP_ABI_CHECK "Log stack and register violations at every translated call" OFF)
if(RECOMP_ABI_CHECK)
    # Both halves need it: the generated code checks, the kernel library logs.
    add_compile_definitions(RECOMP_ABI_CHECK=1)
endif()

add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX)

set(XBOXRECOMP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/xboxrecomp" CACHE PATH "The xboxrecomp toolkit")
if(NOT WIN32)
    # The toolkit's sound, controllers and windows are SDL2 there, whose functions
    # have the same names as SDL3's: ours replace them (patch 0006).
    set(XBOXRECOMP_SDL2 OFF)
    set(XBOXRECOMP_BUILD_D3D8 OFF)
endif()
include(cmake/PatchedToolkit.cmake)
if(NOT WIN32)
    include(cmake/OpenSSL.cmake)
endif()
add_subdirectory(${TOOLKIT_DIR} ${CMAKE_BINARY_DIR}/xboxrecomp)
include(cmake/Dependencies.cmake)

set(RUNTIME_SOURCES
    runtime/main.c
    runtime/options.c
    runtime/screenshots.c
    runtime/settings.c
    runtime/console.c
    runtime/crash.c
    runtime/credit.c
    runtime/d3d.c
    runtime/files.c
    runtime/gamepads.c
    runtime/guest_threads.c
    runtime/imports.c
    runtime/sha256.c
    runtime/manual.c
    runtime/menu.c
    runtime/script.c
    runtime/startup.c
    runtime/threads.c
    runtime/version.c
    runtime/widescreen.c
    runtime/window.c
    runtime/gpu/commands.c
    runtime/gpu/pipelines.c
    runtime/gpu/pixel_shader.c
    runtime/gpu/renderer.c
    runtime/gpu/shader_compiler.c
    runtime/gpu/shader_cross.c
    runtime/gpu/surfaces.c
    runtime/gpu/text.c
    runtime/gpu/textures.c
    runtime/gpu/vertex_shader.c
    runtime/gpu/vertices.c
    runtime/gpu/wide.c
)
if(NOT WIN32)
    list(APPEND RUNTIME_SOURCES runtime/sound_device.c)
endif()

# The revision and the time of the build, written again at every build.
set(version_header "${CMAKE_BINARY_DIR}/generated/version_info.h")
add_custom_target(version_info
    COMMAND ${CMAKE_COMMAND} -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR} -DOUT=${version_header}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/WriteVersion.cmake
    BYPRODUCTS "${version_header}")

# One program per translated version: their generated functions share names.
set(VERSIONS germany europe usa)
set(VERSIONS_FOUND "")
foreach(version ${VERSIONS})
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/gen/${version}/src/recomp_funcs.h")
        list(APPEND VERSIONS_FOUND ${version})
    endif()
endforeach()
message(STATUS "Versions: ${VERSIONS_FOUND}")

# Without any, as in the CI, the programs have our code and an empty place for the
# game's: enough to compile, link and start, not to play.
set(WITHOUT_GAME OFF)
if(NOT VERSIONS_FOUND)
    message(WARNING "No translated version in gen/. Run tools/recompile.py to get a game.")
    set(WITHOUT_GAME ON)
    set(VERSIONS_FOUND ${VERSIONS})
endif()

foreach(version ${VERSIONS_FOUND})
    set(generated "${CMAKE_CURRENT_SOURCE_DIR}/gen/${version}/src")
    if(WITHOUT_GAME)
        set(generated "${TOOLKIT_DIR}/templates/runtime")
        set(generated_sources runtime/no_game.c)
    else()
        file(GLOB generated_sources CONFIGURE_DEPENDS "${generated}/*.c")
    endif()

    file(READ "config/${version}.json" config)
    string(JSON xbe_sha256 GET "${config}" xbe_sha256)
    string(JSON refresh GET "${config}" refresh)

    set(target the-found-expedition-${version})
    add_executable(${target} ${RUNTIME_SOURCES} runtime/manual_${version}.c ${generated_sources})
    target_compile_definitions(${target} PRIVATE
        FE_VERSION="${version}"
        FE_XBE_SHA256="${xbe_sha256}"
        FE_REFRESH=${refresh}
    )
    if(WITHOUT_GAME)
        target_compile_definitions(${target} PRIVATE FE_WITHOUT_GAME=1)
    endif()
    target_include_directories(${target} PRIVATE runtime "${generated}" ${TOOLKIT_DIR}/include
        "${CMAKE_BINARY_DIR}/generated")
    add_dependencies(${target} version_info)
    target_link_libraries(${target} PRIVATE xboxrecomp SDL3::SDL3 glslang SPIRV
        glslang-default-resource-limits spirv-cross-c)
    if(WIN32)
        target_link_libraries(${target} PRIVATE d3d11 d3dcompiler dxgi dxguid winmm dbghelp)
    endif()
    if(MSVC)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
        target_compile_options(${target} PRIVATE /bigobj)
        # /DEBUG: the crash report names the guest function from the pdb.
        # The stack: guest calls nest host calls, and 1 MB is not enough.
        target_link_options(${target} PRIVATE /DEBUG /OPT:REF /STACK:67108864)

        if(WITHOUT_GAME)
            continue()
        endif()
        # MSVC 19.52 never finishes optimising some functions, see config/<version>.json.
        set(list "${CMAKE_CURRENT_SOURCE_DIR}/gen/${version}/unoptimized.txt")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${list}")
        file(STRINGS "${list}" unoptimized)
        foreach(name ${unoptimized})
            set_source_files_properties("${generated}/${name}" PROPERTIES
                COMPILE_OPTIONS "/FI${CMAKE_CURRENT_SOURCE_DIR}/runtime/unoptimized.h")
        endforeach()
    endif()
endforeach()
