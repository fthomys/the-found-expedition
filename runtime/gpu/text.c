#include "text.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void text_add(Text *text, const char *format, ...)
{
    va_list arguments;
    int length;

    va_start(arguments, format);
    length = vsnprintf(NULL, 0, format, arguments);
    va_end(arguments);
    if (text->length + (size_t)length + 1 > text->size) {
        text->size = 2 * text->size + (size_t)length + 4096;
        text->start = realloc(text->start, text->size);
        if (!text->start) {
            fprintf(stderr, "[GPU] out of memory for a shader\n");
            abort();
        }
    }
    va_start(arguments, format);
    vsnprintf(text->start + text->length, (size_t)length + 1, format, arguments);
    va_end(arguments);
    text->length += (size_t)length;
}

void text_free(Text *text)
{
    free(text->start);
    memset(text, 0, sizeof *text);
}
