#include "art.h"

#ifdef _WIN32

#include <windows.h>

const unsigned char *art_file(ArtFile file, size_t *size)
{
    const HRSRC found = FindResourceW(NULL, MAKEINTRESOURCEW(file), MAKEINTRESOURCEW(10));     /* RT_RCDATA */
    const HGLOBAL loaded = found ? LoadResource(NULL, found) : NULL;

    *size = loaded ? SizeofResource(NULL, found) : 0;
    return loaded ? LockResource(loaded) : NULL;
}

#else

#ifdef __APPLE__
#define SECTION ".section __TEXT,__const\n"
#define SYMBOL(name) "_" name
#else
#define SECTION ".section .rodata\n"
#define SYMBOL(name) name
#endif

#define TAKE_IN(name, number, path) \
    __asm__(SECTION ".balign 16\n" SYMBOL("art_" #name) ":\n.incbin \"" path "\"\n" \
            SYMBOL("art_end_" #name) ":\n.byte 0\n.text\n"); \
    extern const unsigned char art_##name[] __attribute__((visibility("hidden"))), \
        art_end_##name[] __attribute__((visibility("hidden")));
ART_FILES(TAKE_IN)

const unsigned char *art_file(ArtFile file, size_t *size)
{
    switch (file) {
#define CASE(name, number, path) \
    case ART_##name: \
        *size = (size_t)(art_end_##name - art_##name); \
        return art_##name;
    ART_FILES(CASE)
    default:
        *size = 0;
        return NULL;
    }
}

#endif
