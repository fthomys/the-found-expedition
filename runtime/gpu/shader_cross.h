#ifndef FE_GPU_SHADER_CROSS_H
#define FE_GPU_SHADER_CROSS_H

#include <stddef.h>
#include <stdint.h>

/* SPIR-V in the languages of the other graphics interfaces, as text to free.
 * NULL with the reason in the log when that fails. `vertex` tells the stage. */
char *shader_to_hlsl(const uint32_t *words, size_t count);
char *shader_to_msl(const uint32_t *words, size_t count, int vertex);

/* HLSL to the bytecode Direct3D 12 takes, to free. Windows only. */
void *shader_compile_hlsl(const char *source, int vertex, size_t *size);

#endif
