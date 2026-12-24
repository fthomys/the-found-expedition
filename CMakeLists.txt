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
# The game libraries find the guest's registers through this (patch 0011).
add_compile_definitions(RECOMP_REGS_BLOCK=1)

if(NOT WIN32)
    # The toolkit's sound, controllers and windows are SDL2 there, whose functions
    # have the same names as SDL3's: ours replace them (patch 0006).
    set(XBOXRECOMP_SDL2 OFF)
    set(XBOXRECOMP_BUILD_D3D8 OFF)
endif()
# One sound device on every system, ours (patch 0016).
set(XBOXRECOMP_HOST_AUDIO ON)
include(cmake/PatchedToolkit.cmake)
if(ANDROID)
    list(PREPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake/android")
elseif(NOT WIN32)
    include(cmake/OpenSSL.cmake)
endif()
add_subdirectory(${TOOLKIT_DIR} ${CMAKE_BINARY_DIR}/xboxrecomp)
include(cmake/Dependencies.cmake)

set(RUNTIME_SOURCES
    runtime/main.c
    runtime/options.c
    runtime/screenshots.c
    runtime/settings.c
    runtime/activity.c
    runtime/console.c
    runtime/crash.c
    runtime/credit.c
    runtime/d3d.c
    runtime/disc.c
    runtime/discord.c
    runtime/files.c
    runtime/fixes.c
    runtime/frame_rate.c
    runtime/game_text.c
    runtime/button_art.c
    runtime/cheats.c
    runtime/controls.c
    runtime/keys.c
    runtime/key_art.c
    runtime/frame_pace.c
    runtime/detail.c
    runtime/button_pictures.c
    runtime/gamepads.c
    runtime/guest_threads.c
    runtime/icon.c
    runtime/imports.c
    runtime/sha256.c
    runtime/library_host.c
    runtime/log.c
    runtime/manual.c
    runtime/manual_europe.c
    runtime/manual_france.c
    runtime/manual_germany.c
    runtime/manual_usa.c
    runtime/menu.c
    runtime/notice.c
    runtime/pad_buttons.c
    runtime/packs.c
    runtime/saves.c
    runtime/script.c
    runtime/sound_device.c
    runtime/sound_mix.c
    runtime/sound_reverb.c
    runtime/tweaks.c
    runtime/sound_spatial.c
    runtime/startup.c
    runtime/streams.c
    runtime/switch2.c
    runtime/threads.c
    runtime/touch.c
    runtime/version.c
    runtime/widescreen.c
    runtime/window.c
    runtime/xbe_form.c
    runtime/gpu/commands.c
    runtime/gpu/known_shaders.c
    runtime/gpu/pipelines.c
    runtime/gpu/pixel_shader.c
    runtime/gpu/renderer.c
    runtime/gpu/shader_compiler.c
    runtime/gpu/shader_cross.c
    runtime/gpu/surfaces.c
    runtime/gpu/text.c
    runtime/gpu/effects.c
    runtime/gpu/texture_packs.c
    runtime/gpu/textures.c
    runtime/gpu/timing.c
    runtime/gpu/vertex_shader.c
    runtime/gpu/vertices.c
    runtime/gpu/video_memory.c
    runtime/gpu/wide.c
    runtime/launcher/art.c
    runtime/launcher/boards.c
    runtime/launcher/browse.c
    runtime/launcher/checkpoint.c
    runtime/launcher/launcher.c
    runtime/launcher/pack_list.c
    runtime/launcher/pads.c
    runtime/launcher/remaster.c
    runtime/launcher/system_tools.c
    runtime/launcher/table_places.c
    runtime/launcher/upscale.c
    runtime/launcher/scene.c
    runtime/launcher/ui.c
    runtime/launcher/update.c
)

# The revision and the time of the build, written again at every build.
set(version_header "${CMAKE_BINARY_DIR}/generated/version_info.h")
add_custom_target(version_info
    COMMAND ${CMAKE_COMMAND} -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR} -DOUT=${version_header}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/WriteVersion.cmake
    BYPRODUCTS "${version_header}")

# What config/<version>.json says about each disc, for runtime/manual_<version>.c.
set(constants "")
foreach(version germany europe usa france)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/config/${version}.json")
    file(READ "config/${version}.json" config)
    string(TOUPPER ${version} upper)
    foreach(key title xbe_sha256 save_folder save_name save_version)
        string(JSON value GET "${config}" ${key})
        string(TOUPPER ${key} name)
        string(APPEND constants "#define ${upper}_${name} \"${value}\"\n")
    endforeach()
    string(JSON value ERROR_VARIABLE none GET "${config}" also_sha256)
    if(none)
        set(value "")
    endif()
    string(APPEND constants "#define ${upper}_ALSO_SHA256 \"${value}\"\n")
    string(JSON value GET "${config}" refresh)
    string(APPEND constants "#define ${upper}_REFRESH ${value}\n")
endforeach()
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/generated/disc_constants.h" CONTENT "${constants}" @ONLY)

# Adds a file as an array of bytes to the C code in the variable `code`.
function(embed code name file)
    set(file "${CMAKE_CURRENT_SOURCE_DIR}/${file}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${file}")
    file(READ "${file}" bytes HEX)
    string(REGEX REPLACE "(..)" "0x\\1," bytes "${bytes}")
    set(${code} "${${code}}static const unsigned char ${name}[] = {${bytes}};\n" PARENT_SCOPE)
endfunction()

# The launcher's fonts, built in: it has to draw before anything else is there.
set(fonts "")
foreach(font hand heading)
    embed(fonts font_${font} third_party/fonts/${font}.ttf)
endforeach()
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/generated/fonts.h" CONTENT "${fonts}" @ONLY)

# The launcher's pictures are too large for arrays in C: a resource on Windows, and what the
# assembler's .incbin takes in elsewhere (runtime/launcher/art.c).
set(art moon.jpg lamp.jpg fire.jpg normal.jpg colour.jpg depth.jpg things.png outlines.png way.png card.jpg card.png
    telegram.jpg telegram.png stamps.png dive.mjpeg grove-moon.jpg grove-lamp.jpg grove-fire.jpg grove-normal.jpg
    grove-colour.jpg grove-depth.jpg grove-water.png rise.mjpeg boards-moon.jpg boards-lamp.jpg boards.png)
set(art_names "")
set(art_resources "")
set(art_files "")
set(art_number 0)
foreach(file ${art})
    set(path "${CMAKE_CURRENT_SOURCE_DIR}/assets/launcher/${file}")
    list(APPEND art_files "${path}")
    math(EXPR art_number "${art_number} + 1")
    string(MAKE_C_IDENTIFIER "${file}" name)
    string(TOUPPER "${name}" name)
    string(APPEND art_names "    ART(${name}, ${art_number}, \"${path}\") \\\n")
    string(APPEND art_resources "${art_number} RCDATA \"${path}\"\n")
endforeach()
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/generated/art_files.h" CONTENT "#define ART_FILES(ART) \\\n${art_names}\n" @ONLY)
set_source_files_properties(runtime/launcher/art.c PROPERTIES OBJECT_DEPENDS "${art_files}")

set(icons "#include <stddef.h>\ntypedef struct { const unsigned char *data; size_t size; } IconFile;\n")
foreach(name launcher game)
    set(list "")
    foreach(size 16 24 32 48 64 128 256)
        embed(icons ${name}_${size} assets/${name}-${size}.png)
        string(APPEND list "{ ${name}_${size}, sizeof ${name}_${size} }, ")
    endforeach()
    string(APPEND icons "static const IconFile ${name}_icons[] = { ${list}};\n")
endforeach()
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/generated/icons.h" CONTENT "${icons}" @ONLY)

# The program holds nothing of the game: it loads a library with the translated code
# of the player's disc (recomp compile).
set(target the-found-expedition)
if(ANDROID)
    # The Java side loads the program as a library, whose name a game library asks for again.
    add_library(${target} SHARED ${RUNTIME_SOURCES} runtime/android.c runtime/launcher/data_folder.c)
    set_target_properties(${target} PROPERTIES OUTPUT_NAME main LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    target_link_libraries(${target} PRIVATE log android)
else()
    add_executable(${target} ${RUNTIME_SOURCES})
endif()
target_include_directories(${target} PRIVATE runtime "${TOOLKIT_DIR}/templates/runtime" ${TOOLKIT_DIR}/include
    third_party/stb "${CMAKE_BINARY_DIR}/generated")
add_dependencies(${target} version_info)
target_link_libraries(${target} PRIVATE xboxrecomp SDL3::SDL3 glslang SPIRV
    glslang-default-resource-limits spirv-cross-c)
# Outside Windows the library takes g_recomp_regs from the program by name.
set_target_properties(${target} PROPERTIES ENABLE_EXPORTS ON)
if(WIN32)
    file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/generated/art.rc" CONTENT "${art_resources}" @ONLY)
    set_source_files_properties("${CMAKE_BINARY_DIR}/generated/art.rc" PROPERTIES OBJECT_DEPENDS "${art_files}")
    target_sources(${target} PRIVATE "${CMAKE_BINARY_DIR}/generated/art.rc" packaging/windows/the-found-expedition.rc
        packaging/windows/the-found-expedition.manifest)
    target_link_libraries(${target} PRIVATE d3d11 d3dcompiler dxgi dxguid winmm dbghelp shell32 ole32
        winusb cfgmgr32)
endif()
if(MSVC)
    target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
    # The pdb names functions in crash reports. Guest calls nest host calls, so 1 MB of stack is not enough.
    # With the windows subsystem a double click opens no console (use_terminal in main.c).
    target_link_options(${target} PRIVATE /DEBUG /OPT:REF /STACK:67108864
        /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
endif()

if(NOT ANDROID)
# Test tones through the sound stage's mixes (tools/sound_check.c); not in the packages.
add_executable(sound-check tools/sound_check.c runtime/sound_mix.c runtime/sound_reverb.c)
target_include_directories(sound-check PRIVATE runtime)
if(NOT WIN32)
    target_link_libraries(sound-check PRIVATE m)
endif()

# Our button pictures as a PNG file to look at (tools/button_sheet.c); not in the packages.
add_executable(button-sheet tools/button_sheet.c runtime/button_art.c runtime/key_art.c runtime/keys.c runtime/settings.c)
target_include_directories(button-sheet PRIVATE runtime)
target_link_libraries(button-sheet PRIVATE SDL3::SDL3)
if(NOT WIN32)
    target_link_libraries(button-sheet PRIVATE m)
endif()

# The keys and buttons a player can give away (tools/controls_check.c); not in the packages.
add_executable(controls-check tools/controls_check.c runtime/gamepads.c runtime/keys.c runtime/pad_buttons.c
    runtime/settings.c runtime/switch2.c)
target_include_directories(controls-check PRIVATE runtime xboxrecomp/src xboxrecomp/src/input)
target_link_libraries(controls-check PRIVATE SDL3::SDL3 $<$<BOOL:${WIN32}>:winusb> $<$<BOOL:${WIN32}>:cfgmgr32>)

# What needs no disc: ctest --preset release. The game itself is tested with tools/run.py and the like.
enable_testing()
add_test(NAME sound COMMAND sound-check)
add_test(NAME controls COMMAND controls-check)
endif()

# The translator, which prepares a disc. Its key is the sha256 of its sources: a disc
# translated by another one is translated again (cmake/RecompKey.cmake).
file(GLOB RECOMP_SOURCES CONFIGURE_DEPENDS recomp/*.c recomp/*.h)
set(RECOMP_KEY_HEADER "${CMAKE_BINARY_DIR}/recomp_key/recomp_key.h")
add_custom_command(OUTPUT ${RECOMP_KEY_HEADER}
    COMMAND ${CMAKE_COMMAND} -DFOLDER=${CMAKE_SOURCE_DIR}/recomp -DOUT=${RECOMP_KEY_HEADER}
        -P ${CMAKE_SOURCE_DIR}/cmake/RecompKey.cmake
    DEPENDS ${RECOMP_SOURCES} ${CMAKE_SOURCE_DIR}/cmake/RecompKey.cmake)
add_executable(recomp ${RECOMP_SOURCES} runtime/sha256.c runtime/xbe_form.c ${RECOMP_KEY_HEADER})
target_include_directories(recomp PRIVATE "${CMAKE_BINARY_DIR}/recomp_key")
target_link_libraries(recomp PRIVATE capstone SDL3::SDL3)
if(ANDROID)
    # Only files with such a name may be started there.
    set_target_properties(recomp PROPERTIES OUTPUT_NAME librecomp.so)
elseif(WIN32)
    target_sources(recomp PRIVATE packaging/windows/the-found-expedition.manifest)
endif()
if(MSVC)
    target_compile_options(recomp PRIVATE /W4)
    target_compile_definitions(recomp PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(recomp PRIVATE -Wall -Wextra)
endif()

include(cmake/Summary.cmake)
