#include "shader_compiler.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL_timer.h>
#include <glslang/Include/glslang_c_interface.h>
#include <glslang/Public/resource_limits_c.h>

#include "shader_cross.h"

SDL_GPUShaderFormat shader_formats(void)
{
    SDL_GPUShaderFormat formats = SDL_GPU_SHADERFORMAT_SPIRV;

#ifdef _WIN32
    formats |= SDL_GPU_SHADERFORMAT_DXBC;
#elif defined(__APPLE__)
    formats |= SDL_GPU_SHADERFORMAT_MSL;
#endif
    return formats;
}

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

/* macOS keeps what it has compiled, by the text of a shader. FE_GPU_FRESH=WORD changes every
 * text, so that a test meets them as on the very first start. */
static char *unseen(char *source)
{
    const char *word = getenv("FE_GPU_FRESH");
    const size_t length = source ? strlen(source) : 0;
    char *longer;

    if (!source || !word || !(longer = realloc(source, length + strlen(word) + 8)))
        return source;
    snprintf(longer + length, strlen(word) + 8, "\n// %s\n", word);
    return longer;
}

void shader_compiler_start(void)
{
    glslang_initialize_process();
}

SDL_GPUShader *shader_compile(SDL_GPUDevice *device, SDL_GPUShaderStage stage, const char *source,
                              uint32_t samplers, uint32_t uniforms)
{
    SDL_GPUShaderCreateInfo info = {
        .entrypoint = "main",
        .format = SDL_GetGPUShaderFormats(device) & shader_formats(),
        .stage = stage,
        .num_samplers = samplers,
        .num_uniform_buffers = uniforms
    };
    const int vertex = stage == SDL_GPU_SHADERSTAGE_VERTEX;
    SDL_GPUShader *shader;
    uint32_t *words;
    char *source_there = NULL;
    void *code = NULL;
    const uint64_t start = SDL_GetTicksNS();

    words = to_spirv(stage, source, &info.code_size);
    if (!words)
        return NULL;
    if (info.format & SDL_GPU_SHADERFORMAT_SPIRV) {
        info.format = SDL_GPU_SHADERFORMAT_SPIRV;
        code = words;
        words = NULL;
    } else if (info.format & SDL_GPU_SHADERFORMAT_DXBC) {
        source_there = shader_to_hlsl(words, info.code_size / sizeof *words);
        if (source_there)
            code = shader_compile_hlsl(source_there, vertex, &info.code_size);
    } else {
        code = unseen(shader_to_msl(words, info.code_size / sizeof *words, vertex));
        info.code_size = code ? strlen(code) + 1 : 0;
        info.entrypoint = "main0";
    }
    info.code = code;
    shader = code ? SDL_CreateGPUShader(device, &info) : NULL;
    if (code && !shader)
        fprintf(stderr, "[GPU] shader: %s\n", SDL_GetError());
    if (getenv("FE_GPU_DEBUG"))
        fprintf(stderr, "[GPU] %s shader took %.1f ms\n", vertex ? "vertex" : "pixel",
                (double)(SDL_GetTicksNS() - start) / 1e6);
    free(source_there);
    free(code);
    free(words);
    return shader;
}
