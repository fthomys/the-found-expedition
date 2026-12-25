# glslang compiles the game's shaders while it runs, SPIRV-Cross translates them for Direct3D and Metal.
include(FetchContent)

set(SDL_STATIC ON CACHE INTERNAL "")
set(SDL_SHARED OFF CACHE INTERNAL "")
set(SDL_TEST_LIBRARY OFF CACHE INTERNAL "")
set(SDL_CAMERA OFF CACHE INTERNAL "")
set(SDL_INSTALL OFF CACHE INTERNAL "")
# There SDL would look for a library that no Windows has; runtime/switch2.c does what it needs it for.
if(WIN32)
    set(SDL_HIDAPI_LIBUSB OFF CACHE INTERNAL "")
endif()
set(ENABLE_OPT OFF CACHE INTERNAL "")
set(ENABLE_HLSL OFF CACHE INTERNAL "")
set(ENABLE_GLSLANG_BINARIES OFF CACHE INTERNAL "")
set(GLSLANG_TESTS OFF CACHE INTERNAL "")
set(GLSLANG_ENABLE_INSTALL OFF CACHE INTERNAL "")
set(SPIRV_CROSS_CLI OFF CACHE INTERNAL "")
set(SPIRV_CROSS_ENABLE_TESTS OFF CACHE INTERNAL "")
set(SPIRV_CROSS_ENABLE_CPP OFF CACHE INTERNAL "")
set(SPIRV_CROSS_ENABLE_REFLECT OFF CACHE INTERNAL "")
set(SPIRV_CROSS_ENABLE_UTIL OFF CACHE INTERNAL "")
set(SPIRV_CROSS_SKIP_INSTALL ON CACHE INTERNAL "")
set(CAPSTONE_ARCHITECTURE_DEFAULT OFF CACHE INTERNAL "")
set(CAPSTONE_X86_SUPPORT ON CACHE INTERNAL "")

set(sdl_patch "")
if(ANDROID)
    find_package(Git REQUIRED)
    file(GLOB patches CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/patches/sdl/*.patch")
    # The number is only there so that one patch more runs it again.
    list(LENGTH patches count)
    set(sdl_patch PATCH_COMMAND ${CMAKE_COMMAND} -DGIT=${GIT_EXECUTABLE} -DPATCHES=${CMAKE_CURRENT_SOURCE_DIR}/patches/sdl
        -DCOUNT=${count} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/ApplyPatches.cmake)
endif()

FetchContent_Declare(SDL3
    URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
    URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
    ${sdl_patch}
    EXCLUDE_FROM_ALL SYSTEM)
FetchContent_Declare(glslang
    URL https://github.com/KhronosGroup/glslang/archive/refs/tags/16.7.0.tar.gz
    URL_HASH SHA256=68b6beb0d4575fdac61b0530a46a427993543124f751fd08954048b4bf6ec04e
    EXCLUDE_FROM_ALL SYSTEM)
FetchContent_Declare(spirv_cross
    URL https://github.com/KhronosGroup/SPIRV-Cross/archive/refs/tags/vulkan-sdk-1.4.370.0.tar.gz
    URL_HASH SHA256=b18cbcbc564ba21853e2d77956de949157cf70cf50928a7f97a5287e70494093
    EXCLUDE_FROM_ALL SYSTEM)
# Decodes x86 for recomp/. A newer one has to translate every disc to the same files (tools/recompile.py --from disasm).
FetchContent_Declare(capstone
    URL https://github.com/capstone-engine/capstone/archive/refs/tags/5.0.9.tar.gz
    URL_HASH SHA256=0619da31af08152600af95c481527ef6d756c0a8404fca7544a4fdf6dfc2c0f9
    EXCLUDE_FROM_ALL SYSTEM)
if(NOT EXISTS "${FETCHCONTENT_BASE_DIR}/capstone-src")
    message(STATUS "Downloading SDL3, glslang, SPIRV-Cross and Capstone, 30 MB")
endif()
FetchContent_MakeAvailable(SDL3 glslang spirv_cross capstone)
