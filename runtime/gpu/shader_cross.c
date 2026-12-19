#include "shader_cross.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <spirv_cross_c.h>

typedef struct {
    spvc_context context;
    spvc_compiler compiler;
    spvc_compiler_options options;
} Translation;

static char *failed(Translation *t)
{
    fprintf(stderr, "[GPU] shader translation: %s\n", spvc_context_get_last_error_string(t->context));
    spvc_context_destroy(t->context);
    return NULL;
}

static int begin(Translation *t, spvc_backend backend, const uint32_t *words, size_t count)
{
    spvc_parsed_ir ir;

    return spvc_context_create(&t->context) == SPVC_SUCCESS
           && spvc_context_parse_spirv(t->context, words, count, &ir) == SPVC_SUCCESS
           && spvc_context_create_compiler(t->context, backend, ir,
                                           SPVC_CAPTURE_MODE_TAKE_OWNERSHIP, &t->compiler)
                  == SPVC_SUCCESS
           && spvc_compiler_create_compiler_options(t->compiler, &t->options) == SPVC_SUCCESS;
}

static char *finish(Translation *t)
{
    const char *source;
    char *copy;

    if (spvc_compiler_install_compiler_options(t->compiler, t->options) != SPVC_SUCCESS
        || spvc_compiler_compile(t->compiler, &source) != SPVC_SUCCESS)
        return failed(t);
    copy = malloc(strlen(source) + 1);
    if (copy)
        strcpy(copy, source);
    spvc_context_destroy(t->context);
    return copy;
}

char *shader_to_hlsl(const uint32_t *words, size_t count)
{
    Translation t = { 0 };

    if (!begin(&t, SPVC_BACKEND_HLSL, words, count))
        return failed(&t);
    /* 5.1 keeps the sets of the bindings as register spaces, as SDL wants them. */
    spvc_compiler_options_set_uint(t.options, SPVC_COMPILER_OPTION_HLSL_SHADER_MODEL, 51);
    /* Direct3D 12 has no point size: points are one pixel large there. */
    spvc_compiler_options_set_bool(t.options, SPVC_COMPILER_OPTION_HLSL_POINT_SIZE_COMPAT, SPVC_TRUE);
    return finish(&t);
}

char *shader_to_msl(const uint32_t *words, size_t count, int vertex)
{
    const SpvExecutionModel stage = vertex ? SpvExecutionModelVertex : SpvExecutionModelFragment;
    Translation t = { 0 };

    if (!begin(&t, SPVC_BACKEND_MSL, words, count))
        return failed(&t);
    spvc_compiler_options_set_uint(t.options, SPVC_COMPILER_OPTION_MSL_VERSION,
                                   SPVC_MAKE_MSL_VERSION(2, 1, 0));
    /* SDL counts textures and uniform blocks from 0, each on their own. */
    for (unsigned i = 0; i < 4; i++) {
        spvc_msl_resource_binding texture, uniforms;

        spvc_msl_resource_binding_init(&texture);
        texture.stage = stage;
        texture.desc_set = vertex ? 0 : 2;
        texture.binding = texture.msl_texture = texture.msl_sampler = i;
        spvc_msl_resource_binding_init(&uniforms);
        uniforms.stage = stage;
        uniforms.desc_set = vertex ? 1 : 3;
        uniforms.binding = uniforms.msl_buffer = i;
        spvc_compiler_msl_add_resource_binding(t.compiler, &texture);
        spvc_compiler_msl_add_resource_binding(t.compiler, &uniforms);
    }
    return finish(&t);
}

#ifdef _WIN32

#define COBJMACROS
#include <windows.h>
#include <d3dcompiler.h>

void *shader_compile_hlsl(const char *source, int vertex, size_t *size)
{
    ID3DBlob *code = NULL, *messages = NULL;
    void *copy = NULL;

    if (FAILED(D3DCompile(source, strlen(source), NULL, NULL, NULL, "main",
                          vertex ? "vs_5_1" : "ps_5_1", D3DCOMPILE_OPTIMIZATION_LEVEL1, 0,
                          &code, &messages))) {
        fprintf(stderr, "[GPU] HLSL: %s\n%s\n",
                messages ? (const char *)ID3D10Blob_GetBufferPointer(messages) : "no reason given",
                source);
    } else {
        *size = ID3D10Blob_GetBufferSize(code);
        copy = malloc(*size);
        if (copy)
            memcpy(copy, ID3D10Blob_GetBufferPointer(code), *size);
    }
    if (messages)
        ID3D10Blob_Release(messages);
    if (code)
        ID3D10Blob_Release(code);
    return copy;
}

#else

void *shader_compile_hlsl(const char *source, int vertex, size_t *size)
{
    (void)source; (void)vertex; (void)size;
    return NULL;
}

#endif
