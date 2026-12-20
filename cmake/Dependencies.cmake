# SDL3 for the window and the graphics card, glslang to compile shaders while
# the game runs and SPIRV-Cross to translate them for Direct3D and Metal.
# Pinned by hash, linked statically.
include(FetchContent)

set(SDL_STATIC ON CACHE INTERNAL "")
set(SDL_SHARED OFF CACHE INTERNAL "")
set(SDL_TEST_LIBRARY OFF CACHE INTERNAL "")
set(SDL_CAMERA OFF CACHE INTERNAL "")
set(SDL_INSTALL OFF CACHE INTERNAL "")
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

FetchContent_Declare(SDL3
    URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
    URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
    EXCLUDE_FROM_ALL SYSTEM)
FetchContent_Declare(glslang
    URL https://github.com/KhronosGroup/glslang/archive/refs/tags/16.7.0.tar.gz
    URL_HASH SHA256=68b6beb0d4575fdac61b0530a46a427993543124f751fd08954048b4bf6ec04e
    EXCLUDE_FROM_ALL SYSTEM)
FetchContent_Declare(spirv_cross
    URL https://github.com/KhronosGroup/SPIRV-Cross/archive/refs/tags/vulkan-sdk-1.4.370.0.tar.gz
    URL_HASH SHA256=b18cbcbc564ba21853e2d77956de949157cf70cf50928a7f97a5287e70494093
    EXCLUDE_FROM_ALL SYSTEM)
# Decodes x86 for recomp/. The same version as in tools/translator.py: both have to read alike.
FetchContent_Declare(capstone
    URL https://github.com/capstone-engine/capstone/archive/refs/tags/5.0.7.tar.gz
    URL_HASH SHA256=6427a724726d161d1e05fb49fff8cd0064f67836c04ffca3c11d6d859e719caa
    EXCLUDE_FROM_ALL SYSTEM)
if(NOT EXISTS "${FETCHCONTENT_BASE_DIR}/capstone-src")
    message(STATUS "Downloading SDL3, glslang, SPIRV-Cross and Capstone, 30 MB")
endif()
FetchContent_MakeAvailable(SDL3 glslang spirv_cross capstone)
