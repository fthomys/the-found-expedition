#ifndef FE_GPU_SHADER_COMPILER_H
#define FE_GPU_SHADER_COMPILER_H

#include <SDL3/SDL_gpu.h>

/* Turns GLSL 4.50 into a shader of the device's own kind. `samplers` and
 * `uniforms` are how many of them the source declares. NULL when it does not
 * compile, with the reason and the source in the log. */
SDL_GPUShader *shader_compile(SDL_GPUDevice *device, SDL_GPUShaderStage stage, const char *source,
                              uint32_t samplers, uint32_t uniforms);

#endif
