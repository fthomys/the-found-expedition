# Writes version_info.h for runtime/version.c at every build: the git revision, "+" for
# changes not committed, a release tag when the tree is clean, the time of the commit, and
# the minute of the build in UTC. Run with -DSOURCE=<repository> -DOUT=<file> -P.
find_package(Git QUIET)

set(revision "")
set(tag "")
set(committed "")
if(GIT_FOUND)
    execute_process(COMMAND ${GIT_EXECUTABLE} log -1 --format=%ct
        WORKING_DIRECTORY "${SOURCE}" OUTPUT_VARIABLE committed
        OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    execute_process(COMMAND ${GIT_EXECUTABLE} rev-parse --short HEAD
        WORKING_DIRECTORY "${SOURCE}" OUTPUT_VARIABLE revision
        OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    execute_process(COMMAND ${GIT_EXECUTABLE} status --porcelain --untracked-files=no
        WORKING_DIRECTORY "${SOURCE}" OUTPUT_VARIABLE changes
        OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(revision AND changes)
        string(APPEND revision "+")
    elseif(revision)
        execute_process(COMMAND ${GIT_EXECUTABLE} describe --tags --exact-match --match "v[0-9]*" HEAD
            WORKING_DIRECTORY "${SOURCE}" OUTPUT_VARIABLE tag
            OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    endif()
endif()
if(NOT revision)
    set(revision "dev")
endif()
if(NOT committed)
    set(committed "0")
endif()
set(shown "${revision}")
if(tag)
    set(shown "${tag} (${revision})")
endif()
string(TIMESTAMP built "%Y-%m-%d %H:%M" UTC)

set(text "#define FE_REVISION \"${revision}\"\n#define FE_SHOWN \"${shown}\"\n#define FE_BUILT \"${built}\"\n#define FE_COMMITTED ${committed}LL\n")
# Within the same minute nothing is compiled or linked again.
if(EXISTS "${OUT}")
    file(READ "${OUT}" before)
endif()
if(NOT before STREQUAL text)
    file(WRITE "${OUT}" "${text}")
endif()
