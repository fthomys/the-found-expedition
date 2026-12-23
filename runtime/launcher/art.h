#ifndef FOUND_EXPEDITION_ART_H
#define FOUND_EXPEDITION_ART_H

#include <stddef.h>

#include "art_files.h"

/* The pictures in assets/launcher/, built into the program: ART_MOON_JPG and so on. */
#define ART_NAME(name, number, path) ART_##name = number,
typedef enum { ART_FILES(ART_NAME) ART_COUNT } ArtFile;
#undef ART_NAME

const unsigned char *art_file(ArtFile file, size_t *size);

#endif
