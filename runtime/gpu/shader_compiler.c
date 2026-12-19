#include "shader_compiler.h"

#include <stdio.h>
#include <stdlib.h>

#include <glslang/Include/glslang_c_interface.h>
#include <glslang/Public/resource_limits_c.h>

/* GLSL to SPIR-V, which Vulkan takes as it is. */
static uint32_t *to_spirv(SDL_GPUShaderStage stage, const char *source, size_t *size)
{
    const glslang_stage_t glslang_stage =
        stage == SDL_GPU_SHADERSTAGE_VERTEX ? GLSLANG_STAGE_VERTEX : GLSLANG_STAGE_FRAGMENT;
    const glslang_input_t input = {
        .language = GLSLANG_SOURCE_GLSL,
        .stage = glslang_stage,
        .client = GLSLANG_CLIENT_VULKAN,
        .client_version = GLSLANG_TARGET_VULKAN_1_0,
        .target_language = GLSLANG_TARGET_SPV,
        .target_language_version = GLSLANG_TARGET_SPV_1_0,
        .code = source,
        .default_version = 450,
        .default_profile = GLSLANG_CORE_PROFILE,
        .messages = GLSLANG_MSG_SPV_RULES_BIT | GLSLANG_MSG_VULKAN_RULES_BIT,
        .resource = glslang_default_resource()
    };
    glslang_shader_t *shader = glslang_shader_create(&input);
    glslang_program_t *program = glslang_program_create();
    uint32_t *words = NULL;

    glslang_program_add_shader(program, shader);
    if (!glslang_shader_preprocess(shader, &input) || !glslang_shader_parse(shader, &input)) {
        fprintf(stderr, "[GPU] shader: %s\n%s\n", glslang_shader_get_info_log(shader), source);
    } else if (!glslang_program_link(program, input.messages)) {
        fprintf(stderr, "[GPU] shader: %s\n%s\n", glslang_program_get_info_log(program), source);
    } else {
        glslang_program_SPIRV_generate(program, glslang_stage);
        *size = glslang_program_SPIRV_get_size(program) * sizeof *words;
        words = malloc(*size);
        if (words)
            glslang_program_SPIRV_get(program, words);
    }
    glslang_program_delete(program);
    glslang_shader_delete(shader);
    return words;
}

SDL_GPUShader *shader_compile(SDL_GPUDevice *device, SDL_GPUShaderStage stage, const char *source,
                              uint32_t samplers, uint32_t uniforms)
{
    static int started;
    SDL_GPUShaderCreateInfo info = {
        .entrypoint = "main",
        .format = SDL_GPU_SHADERFORMAT_SPIRV,
        .stage = stage,
        .num_samplers = samplers,
        .num_uniform_buffers = uniforms
    };
    SDL_GPUShader *shader;
    uint32_t *words;

    if (!started)
        started = glslang_initialize_process();
    words = to_spirv(stage, source, &info.code_size);
    if (!words)
        return NULL;
    info.code = (const Uint8 *)words;
    shader = SDL_CreateGPUShader(device, &info);
    if (!shader)
        fprintf(stderr, "[GPU] shader: %s\n", SDL_GetError());
    free(words);
    return shader;
}
