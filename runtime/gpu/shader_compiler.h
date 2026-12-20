#ifndef FE_GPU_SHADER_COMPILER_H
#define FE_GPU_SHADER_COMPILER_H

#include <SDL3/SDL_gpu.h>

/* The kinds of shader this build can make, for SDL_CreateGPUDevice(). */
SDL_GPUShaderFormat shader_formats(void);

/* Once, before shaders are made on any thread. */
void shader_compiler_start(void);

/* Turns GLSL 4.50 into a shader of the device's own kind. `samplers` and
 * `uniforms` are how many of them the source declares. NULL when it does not
 * compile, with the reason and the source in the log. */
SDL_GPUShader *shader_compile(SDL_GPUDevice *device, SDL_GPUShaderStage stage, const char *source,
                              uint32_t samplers, uint32_t uniforms);

#endif
