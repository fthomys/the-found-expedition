# The toolkit's kernel asks for OpenSSL outside Windows and calls nothing of it, so on Android,
# which has none, an empty target stands in for it.
if(NOT TARGET OpenSSL::Crypto)
    add_library(OpenSSL::Crypto INTERFACE IMPORTED GLOBAL)
endif()
set(OpenSSL_FOUND TRUE)
