# The toolkit links OpenSSL on Linux and macOS. Homebrew replaces a formula's
# versioned folder at every update, so its stable link in opt/ is used instead, and
# a cached path elsewhere or no longer there is looked up again.
if(APPLE AND NOT OPENSSL_ROOT_DIR AND NOT DEFINED ENV{OPENSSL_ROOT_DIR})
    find_program(BREW brew)
    if(BREW)
        execute_process(COMMAND ${BREW} --prefix openssl OUTPUT_VARIABLE prefix
            OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE failed)
        # brew names the folder even for a formula that is not installed.
        if(NOT failed AND IS_DIRECTORY "${prefix}")
            set(OPENSSL_ROOT_DIR "${prefix}")
        endif()
    endif()
endif()

foreach(entry OPENSSL_INCLUDE_DIR OPENSSL_CRYPTO_LIBRARY OPENSSL_SSL_LIBRARY)
    if(NOT ${entry})
        continue()
    endif()
    set(stale FALSE)
    if(NOT EXISTS "${${entry}}")
        set(stale TRUE)
    elseif(OPENSSL_ROOT_DIR)
        string(FIND "${${entry}}" "${OPENSSL_ROOT_DIR}/" at)
        if(NOT at EQUAL 0)
            set(stale TRUE)
        endif()
    endif()
    if(stale)
        unset(${entry} CACHE)
    endif()
endforeach()
