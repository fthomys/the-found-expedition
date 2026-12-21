#include "effects.h"

#include <stdio.h>
#include <string.h>

#include "commands.h"
#include "gpu.h"
#include "known_shaders.h"
#include "pipelines.h"
#include "shader_compiler.h"

static struct { int sharpen, bloom, colors; } wanted;

/* Strengths per level: sharpening, the brightness from which bloom starts and
 * how much of it is added, saturation and contrast. */
static const float sharpen_amount[3] = { 0.0f, 0.45f, 0.9f };
static const float bloom_from[3] = { 1.0f, 0.72f, 0.62f }, bloom_amount[3] = { 0.0f, 0.22f, 0.4f };
static const float saturation[3] = { 1.0f, 1.12f, 1.25f }, contrast[3] = { 1.0f, 1.04f, 1.08f };

static SDL_GPUShader *corner, *bright, *blur, *finish;
static SDL_GPUSampler *smooth;
static SDL_GPUTexture *source, *small[2];
static uint32_t width, height;     /* of `source`; `small` a quarter each way */
static int broken;

#define FULL_SCREEN \
    "#version 450\n" \
    "layout(location = 0) out vec2 at;\n" \
    "void main() {\n" \
    "    at = vec2(gl_VertexIndex == 1 ? 2.0 : 0.0, gl_VertexIndex == 2 ? 2.0 : 0.0);\n" \
    "    gl_Position = vec4(at.x * 2.0 - 1.0, 1.0 - at.y * 2.0, 0.0, 1.0);\n" \
    "}\n"

/* The bright parts, a quarter as large: four taps between texels cover 4x4. */
static const char bright_source[] =
    "#version 450\n"
    "layout(location = 0) in vec2 at;\n"
    "layout(set = 2, binding = 0) uniform sampler2D picture;\n"
    "layout(std140, set = 3, binding = 0) uniform Effect { vec4 step; vec4 bloom; };\n"
    "layout(location = 0) out vec4 result;\n"
    "void main() {\n"
    "    vec3 sum = texture(picture, at + step.xy * vec2(-1.0, -1.0)).rgb\n"
    "             + texture(picture, at + step.xy * vec2(1.0, -1.0)).rgb\n"
    "             + texture(picture, at + step.xy * vec2(-1.0, 1.0)).rgb\n"
    "             + texture(picture, at + step.xy * vec2(1.0, 1.0)).rgb;\n"
    "    vec3 color = sum * 0.25;\n"
    "    float light = max(color.r, max(color.g, color.b));\n"
    "    result = vec4(color * max(light - bloom.x, 0.0) / max(1.0 - bloom.x, 0.001) / max(light, 0.001), 1.0);\n"
    "}\n";

/* Nine taps of a Gaussian in five, along `step`. */
static const char blur_source[] =
    "#version 450\n"
    "layout(location = 0) in vec2 at;\n"
    "layout(set = 2, binding = 0) uniform sampler2D picture;\n"
    "layout(std140, set = 3, binding = 0) uniform Effect { vec4 step; vec4 bloom; };\n"
    "layout(location = 0) out vec4 result;\n"
    "void main() {\n"
    "    vec3 sum = texture(picture, at).rgb * 0.2270270;\n"
    "    sum += (texture(picture, at + step.xy * 1.3846154).rgb\n"
    "          + texture(picture, at - step.xy * 1.3846154).rgb) * 0.3162162;\n"
    "    sum += (texture(picture, at + step.xy * 3.2307692).rgb\n"
    "          + texture(picture, at - step.xy * 3.2307692).rgb) * 0.0702703;\n"
    "    result = vec4(sum, 1.0);\n"
    "}\n";

/* Sharper within what the neighbours span, so that no edge gets a halo; then the
 * colours and the bloom. */
static const char finish_source[] =
    "#version 450\n"
    "layout(location = 0) in vec2 at;\n"
    "layout(set = 2, binding = 0) uniform sampler2D picture;\n"
    "layout(set = 2, binding = 1) uniform sampler2D glow;\n"
    "layout(std140, set = 3, binding = 0) uniform Effect { vec4 step; vec4 amounts; };\n"
    "layout(location = 0) out vec4 result;\n"
    "void main() {\n"
    "    vec4 middle = texture(picture, at);\n"
    "    vec3 color = middle.rgb;\n"
    "    if (amounts.x > 0.0) {\n"
    "        vec3 left = texture(picture, at - vec2(step.x, 0.0)).rgb;\n"
    "        vec3 right = texture(picture, at + vec2(step.x, 0.0)).rgb;\n"
    "        vec3 up = texture(picture, at - vec2(0.0, step.y)).rgb;\n"
    "        vec3 down = texture(picture, at + vec2(0.0, step.y)).rgb;\n"
    "        vec3 low = min(color, min(min(left, right), min(up, down)));\n"
    "        vec3 high = max(color, max(max(left, right), max(up, down)));\n"
    "        color = clamp(color + amounts.x * (color - (left + right + up + down) * 0.25), low, high);\n"
    "    }\n"
    "    float grey = dot(color, vec3(0.299, 0.587, 0.114));\n"
    "    color = mix(vec3(grey), color, amounts.z);\n"
    "    color = (color - 0.5) * amounts.w + 0.5;\n"
    "    color += texture(glow, at).rgb * amounts.y;\n"
    "    result = vec4(clamp(color, 0.0, 1.0), middle.a);\n"
    "}\n";

void effects_set(int sharpen, int bloom, int colors)
{
    wanted.sharpen = sharpen < 0 ? 0 : sharpen > 2 ? 2 : sharpen;
    wanted.bloom = bloom < 0 ? 0 : bloom > 2 ? 2 : bloom;
    wanted.colors = colors < 0 ? 0 : colors > 2 ? 2 : colors;
}

int effects_on(void)
{
    return !broken && (wanted.sharpen || wanted.bloom || wanted.colors);
}

static int make_shaders(SDL_GPUDevice *device)
{
    const SDL_GPUSamplerCreateInfo linear = {
        .min_filter = SDL_GPU_FILTER_LINEAR, .mag_filter = SDL_GPU_FILTER_LINEAR,
        .address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE
    };

    corner = shader_compile(device, SDL_GPU_SHADERSTAGE_VERTEX, FULL_SCREEN, 0, 0);
    bright = shader_compile(device, SDL_GPU_SHADERSTAGE_FRAGMENT, bright_source, 1, 1);
    blur = shader_compile(device, SDL_GPU_SHADERSTAGE_FRAGMENT, blur_source, 1, 1);
    finish = shader_compile(device, SDL_GPU_SHADERSTAGE_FRAGMENT, finish_source, 2, 1);
    smooth = SDL_CreateGPUSampler(device, &linear);
    return corner && bright && blur && finish && smooth;
}

static SDL_GPUTexture *texture_of(SDL_GPUDevice *device, uint32_t w, uint32_t h)
{
    const SDL_GPUTextureCreateInfo info = {
        .type = SDL_GPU_TEXTURETYPE_2D, .format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM,
        .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET,
        .width = w ? w : 1, .height = h ? h : 1, .layer_count_or_depth = 1, .num_levels = 1
    };

    return SDL_CreateGPUTexture(device, &info);
}

static int make_textures(SDL_GPUDevice *device, uint32_t w, uint32_t h)
{
    if (source && w == width && h == height)
        return 1;
    commands_finish();
    SDL_ReleaseGPUTexture(device, source);
    SDL_ReleaseGPUTexture(device, small[0]);
    SDL_ReleaseGPUTexture(device, small[1]);
    width = w;
    height = h;
    source = texture_of(device, w, h);
    small[0] = texture_of(device, w / 4, h / 4);
    small[1] = texture_of(device, w / 4, h / 4);
    return source && small[0] && small[1];
}

/* One pass of `pixel` over all of `target`, reading `inputs`. */
static void pass(SDL_GPUTexture *target, SDL_GPUShader *pixel, SDL_GPUTexture *const *inputs, int count,
                 const float uniforms[8])
{
    const SDL_GPUColorTargetInfo info = {
        .texture = target, .load_op = SDL_GPU_LOADOP_DONT_CARE, .store_op = SDL_GPU_STOREOP_STORE
    };
    SDL_GPUTextureSamplerBinding bindings[2];
    PipelineState state;
    SDL_GPURenderPass *render;

    memset(&state, 0, sizeof state);
    state.vertex = corner;
    state.pixel = pixel;
    state.primitive = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    state.color_mask = 0xF;
    for (int i = 0; i < count; i++)
        bindings[i] = (SDL_GPUTextureSamplerBinding){ inputs[i], smooth };
    render = SDL_BeginGPURenderPass(commands_buffer(), &info, 1, NULL);
    SDL_BindGPUGraphicsPipeline(render, known_pipeline(&state));
    SDL_BindGPUFragmentSamplers(render, 0, bindings, (Uint32)count);
    SDL_PushGPUFragmentUniformData(commands_buffer(), 0, uniforms, 8 * sizeof(float));
    SDL_DrawGPUPrimitives(render, 3, 1, 0, 0);
    SDL_EndGPURenderPass(render);
}

void effects_apply(Surface *world)
{
    SDL_GPUDevice *device = gpu_device();
    const uint32_t scale = surfaces_scale();
    SDL_GPUTexture *picture;
    SDL_GPUCopyPass *copy;
    const int bloom = wanted.bloom;

    if (!effects_on())
        return;
    if (!corner && !make_shaders(device)) {
        fprintf(stderr, "[GPU] the effects on the picture are not supported here\n");
        broken = 1;
        return;
    }
    if (!make_textures(device, world->width * scale, world->height * scale))
        return;
    /* What the world looks like so far, to read while its picture is written. */
    picture = surface_picture(world);
    commands_end_pass();
    copy = SDL_BeginGPUCopyPass(commands_buffer());
    SDL_CopyGPUTextureToTexture(copy, &(SDL_GPUTextureLocation){ .texture = picture },
                                &(SDL_GPUTextureLocation){ .texture = source }, width, height, 1, false);
    SDL_EndGPUCopyPass(copy);
    if (bloom) {
        const float into_small[8] = { 1.0f / (float)width, 1.0f / (float)height, 0, 0, bloom_from[bloom] };
        const float across[8] = { 4.0f / (float)width, 0, 0, 0 }, down[8] = { 0, 4.0f / (float)height, 0, 0 };

        pass(small[0], bright, &source, 1, into_small);
        pass(small[1], blur, &small[0], 1, across);
        pass(small[0], blur, &small[1], 1, down);
    }
    {
        const float last[8] = {
            1.0f / (float)width, 1.0f / (float)height, 0, 0,
            sharpen_amount[wanted.sharpen], bloom_amount[bloom], saturation[wanted.colors],
            contrast[wanted.colors]
        };
        SDL_GPUTexture *inputs[2] = { source, small[0] };

        if (!bloom) {
            /* Nothing to add: the bloom's texture is black from its last clear or unused. */
            const SDL_GPUColorTargetInfo black = {
                .texture = small[0], .load_op = SDL_GPU_LOADOP_CLEAR, .store_op = SDL_GPU_STOREOP_STORE
            };

            SDL_EndGPURenderPass(SDL_BeginGPURenderPass(commands_buffer(), &black, 1, NULL));
        }
        pass(surface_picture_to_change(world), finish, inputs, 2, last);
    }
}
