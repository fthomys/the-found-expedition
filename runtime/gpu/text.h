#ifndef FE_GPU_TEXT_H
#define FE_GPU_TEXT_H

#include <stddef.h>

/* A string that grows, for writing shaders. Start with { 0 }. */
typedef struct {
    char *start;
    size_t length, size;
} Text;

void text_add(Text *text, const char *format, ...);
void text_free(Text *text);

#endif
