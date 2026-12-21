# Writes RECOMP_KEY, the sha256 of the translator's sources, into OUT. A disc whose
# gen/<version>/stamp.json has another key is translated again by recomp prepare.
# The line ends are left out, which a checkout on Windows changes.
#   cmake -DFOLDER=recomp -DOUT=recomp_key.h -P cmake/RecompKey.cmake
file(GLOB files "${FOLDER}/*.c" "${FOLDER}/*.h")
list(SORT files)
set(text "")
foreach(file IN LISTS files)
    file(READ "${file}" part)
    string(REPLACE "\r" "" part "${part}")
    string(APPEND text "${part}")
endforeach()
string(SHA256 key "${text}")
set(header "#define RECOMP_KEY \"${key}\"\n")
set(old "")
if(EXISTS "${OUT}")
    file(READ "${OUT}" old)
endif()
if(NOT old STREQUAL header)
    file(WRITE "${OUT}" "${header}")
endif()
