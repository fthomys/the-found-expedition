#include "scene.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "stb_image.h"

#include "../gpu/shader_compiler.h"
#include "../log.h"
#include "art.h"

/* What the shader reads, in the order of its samplers. The last two are only on the table. */
enum { PLATE_DEPTH = 5, PLATE_WAY, PLATE_OUTLINES, PLATES };
static const ArtFile plates[PLACES][PLATES] = {
    { ART_MOON_JPG, ART_LAMP_JPG, ART_FIRE_JPG, ART_NORMAL_JPG, ART_COLOUR_JPG, ART_DEPTH_JPG, ART_WAY_PNG, ART_OUTLINES_PNG },
    { ART_GROVE_MOON_JPG, ART_GROVE_LAMP_JPG, ART_GROVE_FIRE_JPG, ART_GROVE_NORMAL_JPG, ART_GROVE_COLOUR_JPG,
      ART_GROVE_DEPTH_JPG }
};

static SDL_Renderer *renderer;
static SDL_GPUDevice *device;
static SDL_GPUTexture *textures[PLACES][PLATES], *target;
static SDL_GPUSampler *sampler;
static SDL_GPUGraphicsPipeline *pipeline;
static SDL_Texture *picture, *sheets[SHEET_COUNT], *screen, *spot;
static int picture_w, picture_h;
static unsigned char *things;

/* How near everything is, for the processor. */
static struct {
    unsigned char *pixels;
    int w, h;
} depths[PLACES];

static struct {
    ArtFile file;
    int count;
    const unsigned char *data[SDL_max(DIVE_FRAMES, RISE_FRAMES) + 1];
} films[FILMS] = { { ART_DIVE_MJPEG, DIVE_FRAMES }, { ART_RISE_MJPEG, RISE_FRAMES } };

static const char corner_source[] =
    "#version 450\n"
    "layout(location = 0) out vec2 at;\n"
    "void main() {\n"
    "    at = vec2(gl_VertexIndex == 1 ? 2.0 : 0.0, gl_VertexIndex == 2 ? 2.0 : 0.0);\n"
    "    gl_Position = vec4(at.x * 2.0 - 1.0, 1.0 - at.y * 2.0, 0.0, 1.0);\n"
    "}\n";

/* The light is added as it is in the scene and developed once at the end. still_light() is the same
 * without what moves, and tools/launcher_art.py develops the dive with the same numbers. */
static const char light_source[] =
    "#version 450\n"
    "layout(location = 0) in vec2 at;\n"
    "layout(location = 0) out vec4 result;\n"
    "layout(set = 2, binding = 0) uniform sampler2D moon;\n"
    "layout(set = 2, binding = 1) uniform sampler2D lamp;\n"
    "layout(set = 2, binding = 2) uniform sampler2D fire;\n"
    "layout(set = 2, binding = 3) uniform sampler2D normals;\n"
    "layout(set = 2, binding = 4) uniform sampler2D colours;\n"
    "layout(set = 2, binding = 5) uniform sampler2D depth;\n"
    "layout(set = 2, binding = 6) uniform sampler2D way;\n"
    "layout(set = 2, binding = 7) uniform sampler2D outlines;\n"
    "layout(std140, set = 3, binding = 0) uniform State {\n"
    "    vec4 light;\n"         /* time, lamp, 1 in the grove, way */
    "    vec4 pointer;\n"       /* x, y, thing, glow */
    "    vec4 shift;\n"         /* how much it shifts */
    "    vec4 box;\n"           /* where the outline of the thing is on the stage */
    "    vec4 from;\n"          /* and on its sheet, and how large that is */
    "};\n"
    "const vec2 stage = vec2(1920.0, 1080.0);\n"
    "vec3 linear(vec3 c, float scale) { return pow(c, vec3(2.2)) * scale; }\n"
    "float hash(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }\n"
    "float noise(vec2 p) {\n"
    "    vec2 i = floor(p), f = fract(p);\n"
    "    f = f * f * (3.0 - 2.0 * f);\n"
    "    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);\n"
    "}\n"
    "float clouds(vec2 p) {\n"
    "    float sum = 0.0, share = 0.5;\n"
    "    for (int i = 0; i < 5; i++) { sum += share * noise(p); p = p * 2.03 + 17.1; share *= 0.5; }\n"
    "    return sum;\n"
    "}\n"
    /* Pixels of the stage to the edge of the thing, below 0 on it. */
    "float to_edge(vec2 uv) {\n"
    "    vec2 on_sheet = from.xy + clamp(uv * stage - box.xy, vec2(0.5), box.zw - 0.5);\n"
    "    return (textureLod(outlines, on_sheet / from.zw, 0.0).r * 255.0 - 128.0) / " OUTLINE_STEPS ";\n"
    "}\n"
    /* What rises from `from`, `size` wide and high. */
    "float steam(vec2 px, vec2 from, vec2 size, float time) {\n"
    "    vec2 s = (px - from) / size;\n"
    "    if (abs(s.x) > 0.95 || abs(s.y) > 1.0) return 0.0;\n"
    "    float dense = clouds(vec2(s.x * 1.8 + 0.6 * sin(s.y * 3.0 + time * 0.5), s.y * 2.4 + time * 0.55))\n"
    "                * (1.0 - smoothstep(0.1, 0.75, abs(s.x + 0.15 * sin(s.y * 4.0 + time * 0.7))))\n"
    "                * smoothstep(-1.0, -0.35, s.y) * (1.0 - smoothstep(-0.25, 0.08, s.y));\n"
    "    return dense * dense;\n"
    "}\n"
    "void main() {\n"
    "    float time = light.x, burning = light.y, grove = light.z, table = 1.0 - grove;\n"
    "    vec2 px = at * stage, towards = pointer.xy / stage - 0.5;\n"
    "    vec2 uv = at + towards * shift.x * (texture(depth, at).r - 0.5) * vec2(0.013, 0.010);\n"
    "    float flicker = burning * (0.84 + 0.22 * noise(vec2(time * 6.3, 3.0)) + 0.10 * noise(vec2(time * 17.0, 12.0)));\n"
    "    vec3 c = linear(texture(moon, uv).rgb, " MOON_SCALE ") * (0.62 + 1.7 * (1.0 - burning))\n"
    "           + linear(texture(lamp, uv).rgb, " LAMP_SCALE ") * flicker\n"
    "           + linear(texture(fire, uv).rgb, " FIRE_SCALE ") * (0.7 + 0.5 * clouds(vec2(time * 1.6, 4.0))) * 0.7;\n"
    "    vec3 colour = linear(texture(colours, uv).rgb, 1.0);\n"
    "    vec3 normal = normalize(texture(normals, uv).rgb * 2.0 - 1.0);\n"
    "    vec3 beam = vec3(pointer.xy - px, 190.0);\n"
    "    float near = 1.0 / (1.0 + dot(beam, beam) / 60000.0);\n"
    "    c += colour * vec3(1.0, 0.72, 0.42) * 0.75 * max(dot(normal, normalize(beam)), 0.0) * near * near;\n"
    "    vec4 route = texture(way, uv);\n"
    "    float red = max(route.r * smoothstep(light.w + 0.01, light.w - 0.01, route.g), route.b * step(0.99, light.w)) * table;\n"
    "    vec3 around = linear(textureLod(lamp, uv, 5.0).rgb, " LAMP_SCALE ") * flicker + 0.05;\n"
    "    c = mix(c, vec3(1.5, 0.105, 0.03) * around, red * 0.95);\n"
    "    if (pointer.z > 0.5) {\n"
    "        float soft = max(fwidth(px.x), 0.8), inside = 1.0 - smoothstep(-soft, soft, to_edge(uv));\n"
    /* The line shifts with what is around it, or it would be torn wherever something near ends. */
    "        float beyond = to_edge(at + towards * shift.x * (textureLod(depth, at, 4.0).r - 0.5) * vec2(0.013, 0.010));\n"
    "        float beside = max(1.0 - smoothstep(5.0 - soft, 5.0 + soft, beyond), 0.5 - 0.5 * smoothstep(4.0, 14.0, beyond));\n"
    "        c += (colour * vec3(1.0, 0.72, 0.40) * 0.26 + c * 0.45) * inside * pointer.w;\n"
    "        c += vec3(1.0, 0.50, 0.12) * beside * (1.0 - inside) * 0.8 * pointer.w;\n"
    "    }\n"
    /* Steam over the mug, smoke over the burnt leaf, and the glow around the lamp. */
    "    c += vec3(0.55, 0.42, 0.30) * steam(px, vec2(112.0, 372.0), vec2(64.0, 230.0), time) * 0.55 * (0.3 + 0.7 * burning) * table;\n"
    "    c += vec3(0.42, 0.36, 0.33) * steam(px, vec2(1800.0, 916.0), vec2(74.0, 250.0), time * 0.8 + 40.0) * 0.5 * table;\n"
    /* Air that drifts between the trunks. */
    "    if (grove > 0.5) {\n"
    "        float drift = clouds(vec2(at.x * 4.0 + time * 0.045, at.y * 6.0)) * clouds(vec2(at.x * 2.3 - time * 0.03, at.y * 3.5 + 5.0));\n"
    "        c += vec3(0.16, 0.36, 0.44) * drift * drift * smoothstep(0.25, 0.75, 1.0 - texture(depth, uv).r) * smoothstep(0.1, 0.6, at.y);\n"
    "    }\n"
    "    float away = length(px - mix(vec2(1131.0, 118.0), vec2(1190.0, 1052.0), grove));\n"
    "    c += vec3(1.0, 0.42, 0.10) * (0.16 * exp(-away / 90.0) + 0.035 * exp(-away / 380.0)) * flicker;\n"
    "    c *= (1.0 + 1.15 * table * burning * smoothstep(640.0, 1000.0, px.y)) * 1.02;\n"
    "    vec2 edge = at - 0.5;\n"
    "    c *= 1.0 - 0.55 * dot(edge, edge);\n"
    "    c = clamp(c * (2.51 * c + 0.03) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0);\n"
    "    c = mix(c * 12.92, 1.055 * pow(max(c, vec3(1e-5)), vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));\n"
    "    result = vec4(c + (hash(px + fract(time)) - 0.5) * 0.012, 1.0);\n"
    "}\n";

static unsigned char *read_picture(ArtFile file, int channels, int *w, int *h)
{
    size_t size;
    const unsigned char *data = art_file(file, &size);
    unsigned char *pixels = data ? stbi_load_from_memory(data, (int)size, w, h, &(int){ 0 }, channels) : NULL;

    if (!pixels)
        log_line(LOG_ERROR, "launcher", "picture %d cannot be read", (int)file);
    return pixels;
}

/* Pictures are read side by side: one after the other they are most of the time the window takes to open. */
typedef struct {
    ArtFile file;
    int channels, w, h;
    unsigned char *pixels;
    SDL_Thread *thread;
} Reading;

/* What the grove needs, which is read while the table is already there. */
static Reading grove[PLATES];

/* The sheet of boards as it is and in half its size: scaled down any further in one go it would look scratched. */
enum { BOARDS_FULL, BOARDS_HALF, BOARDS_SIZES };
static struct {
    SDL_Thread *thread;
    unsigned char *pixels[BOARDS_SIZES];
    int w, h;
    SDL_Texture *textures[BOARDS_SIZES];
} boards;

static int SDLCALL read_file(void *of)
{
    Reading *reading = of;

    reading->pixels = read_picture(reading->file, reading->channels, &reading->w, &reading->h);
    return 0;
}

static void begin_reading(Reading *reading, ArtFile file, int channels)
{
    *reading = (Reading){ .file = file, .channels = channels };
    reading->thread = SDL_CreateThread(read_file, "picture", reading);
    if (!reading->thread)
        read_file(reading);
}

static void wait_for(Reading *reading)
{
    SDL_WaitThread(reading->thread, NULL);
    reading->thread = NULL;
}

static void drop_reading(Reading *reading)
{
    wait_for(reading);
    stbi_image_free(reading->pixels);
    *reading = (Reading){ 0 };
}

static SDL_GPUTexture *upload(const unsigned char *pixels, int w, int h, bool levels)
{
    const Uint32 count = levels ? (Uint32)log2f((float)SDL_max(w, h)) + 1 : 1, size = (Uint32)(4 * w * h);
    const SDL_GPUTextureCreateInfo info = {
        .type = SDL_GPU_TEXTURETYPE_2D, .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | (levels ? SDL_GPU_TEXTUREUSAGE_COLOR_TARGET : 0),
        .width = (Uint32)w, .height = (Uint32)h, .layer_count_or_depth = 1, .num_levels = count
    };
    const SDL_GPUTransferBufferCreateInfo room = { .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = size };
    SDL_GPUTexture *texture = SDL_CreateGPUTexture(device, &info);
    SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer(device, &room);
    void *mapped = transfer ? SDL_MapGPUTransferBuffer(device, transfer, false) : NULL;
    SDL_GPUCommandBuffer *commands = texture && mapped ? SDL_AcquireGPUCommandBuffer(device) : NULL;

    if (commands) {
        SDL_GPUCopyPass *copy;

        memcpy(mapped, pixels, size);
        SDL_UnmapGPUTransferBuffer(device, transfer);
        copy = SDL_BeginGPUCopyPass(commands);
        SDL_UploadToGPUTexture(copy, &(SDL_GPUTextureTransferInfo){ .transfer_buffer = transfer },
                               &(SDL_GPUTextureRegion){ .texture = texture, .w = (Uint32)w, .h = (Uint32)h, .d = 1 }, false);
        SDL_EndGPUCopyPass(copy);
        if (levels)
            SDL_GenerateMipmapsForGPUTexture(commands, texture);
        SDL_SubmitGPUCommandBuffer(commands);
    }
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    if (commands)
        return texture;
    SDL_ReleaseGPUTexture(device, texture);
    return NULL;
}

static bool open_shader(void)
{
    SDL_GPUShader *corner, *light;
    const SDL_GPUColorTargetDescription output = { .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM };
    SDL_GPUSamplerCreateInfo smooth = {
        .min_filter = SDL_GPU_FILTER_LINEAR, .mag_filter = SDL_GPU_FILTER_LINEAR,
        .mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR, .max_lod = 16,
        .address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE
    };

    if (pipeline)
        return true;
    shader_compiler_start();
    corner = shader_compile(device, SDL_GPU_SHADERSTAGE_VERTEX, corner_source, 0, 0);
    light = shader_compile(device, SDL_GPU_SHADERSTAGE_FRAGMENT, light_source, PLATES, 1);
    if (corner && light)
        pipeline = SDL_CreateGPUGraphicsPipeline(device, &(SDL_GPUGraphicsPipelineCreateInfo){
            .vertex_shader = corner, .fragment_shader = light, .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
            .target_info = { .color_target_descriptions = &output, .num_color_targets = 1 } });
    SDL_ReleaseGPUShader(device, corner);
    SDL_ReleaseGPUShader(device, light);
    sampler = SDL_CreateGPUSampler(device, &smooth);
    if (pipeline && sampler)
        return true;
    log_line(LOG_WARN, "launcher", "no light from the graphics card: %s", SDL_GetError());
    return false;
}

static SDL_Texture *texture_of(const unsigned char *pixels, int w, int h)
{
    SDL_Texture *texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);

    if (texture)
        SDL_UpdateTexture(texture, NULL, pixels, 4 * w);
    return texture;
}

/* A picture with its edge beside it, or white with the picture as what is solid of it. The colours are
 * multiplied by the edge, as the pen's blend modes want them. */
static SDL_Texture *open_sheet(ArtFile colour, ArtFile edge)
{
    int w, h, edge_w, edge_h;
    unsigned char *solid = read_picture(edge, 1, &edge_w, &edge_h);
    unsigned char *pixels = colour ? read_picture(colour, 4, &w, &h) : solid ? malloc((size_t)4 * edge_w * edge_h) : NULL;
    SDL_Texture *texture = NULL;

    if (!colour)
        w = edge_w, h = edge_h;
    if (pixels && solid && w == edge_w && h == edge_h) {
        for (size_t i = 0; i < (size_t)w * h; i++)
            for (int k = 0; k < 4; k++)
                pixels[4 * i + k] = (unsigned char)((colour && k < 3 ? pixels[4 * i + k] : 255) * solid[i] / 255);
        texture = texture_of(pixels, w, h);
    }
    stbi_image_free(solid);
    stbi_image_free(pixels);
    return texture;
}

static void find_frames(SceneFilm film)
{
    size_t size;
    const unsigned char *data = art_file(films[film].file, &size);
    int count = 0;

    /* In the data of a JPEG a zero follows every 0xFF, so this can only be a beginning. */
    for (size_t i = 0; data && i + 2 < size && count < films[film].count; i++)
        if (data[i] == 0xFF && data[i + 1] == 0xD8 && data[i + 2] == 0xFF)
            films[film].data[count++] = data + i;
    for (int i = count; i <= films[film].count; i++)
        films[film].data[i] = data + size;
}

/* Both lights below each other, see SHEET_BOARDS. */
static int SDLCALL make_boards(void *unused)
{
    enum { MOON, LAMP, SOLID, PARTS };
    static const ArtFile files[PARTS] = { ART_BOARDS_MOON_JPG, ART_BOARDS_LAMP_JPG, ART_BOARDS_PNG };
    Reading parts[PARTS];
    unsigned char *full, *half;
    int w, h;

    (void)unused;
    for (int i = 0; i < PARTS; i++)
        begin_reading(&parts[i], files[i], i == SOLID ? 1 : 3);
    for (int i = 0; i < PARTS; i++)
        wait_for(&parts[i]);
    w = parts[SOLID].w;
    h = parts[SOLID].h;
    full = malloc((size_t)8 * w * h);
    half = malloc((size_t)2 * w * h);
    if (full && half && parts[MOON].pixels && parts[LAMP].pixels && parts[SOLID].pixels && parts[MOON].w == w && parts[LAMP].w == w
        && parts[MOON].h == h && parts[LAMP].h == h) {
        for (size_t i = 0; i < (size_t)2 * w * h; i++) {
            const bool lamp = i >= (size_t)w * h;
            const size_t at = lamp ? i - (size_t)w * h : i;
            const unsigned char solid = parts[SOLID].pixels[at];

            for (int k = 0; k < 3; k++)
                full[4 * i + k] = (unsigned char)(parts[lamp ? LAMP : MOON].pixels[3 * at + k] * solid / 255);
            full[4 * i + 3] = lamp ? 0 : solid;
        }
        for (int y = 0; y < h; y++)
            for (int x = 0; x < 4 * (w / 2); x++) {
                const unsigned char *from = full + (size_t)8 * y * w + 2 * (x - x % 4) + x % 4;

                half[(size_t)4 * y * (w / 2) + x] = (unsigned char)((from[0] + from[4] + from[4 * w] + from[4 * w + 4] + 2) / 4);
            }
        boards.w = w;
        boards.h = h;
        boards.pixels[BOARDS_FULL] = full;
        boards.pixels[BOARDS_HALF] = half;
        full = half = NULL;
    }
    free(full);
    free(half);
    for (int i = 0; i < PARTS; i++)
        drop_reading(&parts[i]);
    return 0;
}

/* Hands them over once they are made, or without `wait` one of them if they are. */
static void take_boards(bool wait)
{
    if (!wait && boards.thread && SDL_GetThreadState(boards.thread) != SDL_THREAD_COMPLETE)
        return;
    SDL_WaitThread(boards.thread, NULL);
    boards.thread = NULL;
    for (int i = 0; i < BOARDS_SIZES; i++) {
        if (!boards.pixels[i])
            continue;
        boards.textures[i] = texture_of(boards.pixels[i], boards.w >> i, 2 * boards.h >> i);
        free(boards.pixels[i]);
        boards.pixels[i] = NULL;
        if (!wait)
            return;
    }
}

/* A soft dot for sparks, moths and fireflies. */
static SDL_Texture *open_spot(void)
{
    enum { SIZE = 32 };
    unsigned char pixels[4 * SIZE * SIZE];
    SDL_Texture *texture;

    for (int i = 0; i < SIZE * SIZE; i++) {
        const float x = (i % SIZE + 0.5f) / SIZE * 2 - 1, y = (i / SIZE + 0.5f) / SIZE * 2 - 1;
        const float light = SDL_max(0.0f, 1 - sqrtf(x * x + y * y));

        memset(pixels + 4 * i, 255, 3);
        pixels[4 * i + 3] = (unsigned char)(255 * light * light);
    }
    texture = texture_of(pixels, SIZE, SIZE);
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_ADD);
    return texture;
}

static bool upload_plate(ScenePlace place, int plate, Reading *reading)
{
    wait_for(reading);
    if (reading->pixels)
        textures[place][plate] = upload(reading->pixels, reading->w, reading->h, plate < PLATE_WAY);
    drop_reading(reading);
    return textures[place][plate] != NULL;
}

/* All of the grove that is not there yet, or without `wait` one plate that is read. */
static void take_grove(bool wait)
{
    for (int i = 0; i < PLATES; i++)
        if (grove[i].file && (wait || !grove[i].thread || SDL_GetThreadState(grove[i].thread) == SDL_THREAD_COMPLETE)) {
            upload_plate(PLACE_GROVE, i, &grove[i]);
            if (!wait)
                return;
        }
}

bool scene_open(SDL_Renderer *of, SDL_GPUDevice *with)
{
    int w, h;

    renderer = of;
    device = with;
    if (device && open_shader()) {
        Reading readings[PLATES];
        bool whole = true;

        for (int i = 0; i < PLATES; i++)
            begin_reading(&readings[i], plates[PLACE_TABLE][i], 4);
        for (int i = 0; i < PLATES; i++)
            whole &= upload_plate(PLACE_TABLE, i, &readings[i]);
        if (!whole)
            return false;
        spot = open_spot();
    } else {
        device = NULL;
    }
    depths[PLACE_TABLE].pixels = read_picture(ART_DEPTH_JPG, 1, &depths[PLACE_TABLE].w, &depths[PLACE_TABLE].h);
    things = read_picture(ART_THINGS_PNG, 1, &w, &h);
    sheets[SHEET_CARD] = open_sheet(ART_CARD_JPG, ART_CARD_PNG);
    sheets[SHEET_TELEGRAM] = open_sheet(ART_TELEGRAM_JPG, ART_TELEGRAM_PNG);
    sheets[SHEET_STAMPS] = open_sheet((ArtFile)0, ART_STAMPS_PNG);
    find_frames(FILM_DIVE);
    find_frames(FILM_RISE);
    for (int i = 0; device && i < PLATES; i++)
        if (plates[PLACE_GROVE][i])
            begin_reading(&grove[i], plates[PLACE_GROVE][i], 4);
    boards.thread = SDL_CreateThread(make_boards, "boards", NULL);
    if (!boards.thread)
        make_boards(NULL);
    return depths[PLACE_TABLE].pixels && things && w == STAGE_W && h == STAGE_H && sheets[SHEET_CARD] && sheets[SHEET_TELEGRAM]
           && sheets[SHEET_STAMPS];
}

static void drop_picture(void)
{
    SDL_DestroyTexture(picture);
    if (device)
        SDL_ReleaseGPUTexture(device, target);
    picture = NULL;
    target = NULL;
}

void scene_close(void)
{
    drop_picture();
    for (int i = 0; i < PLATES; i++)
        drop_reading(&grove[i]);
    SDL_WaitThread(boards.thread, NULL);
    for (int i = 0; i < BOARDS_SIZES; i++) {
        SDL_DestroyTexture(boards.textures[i]);
        free(boards.pixels[i]);
    }
    SDL_zero(boards);
    for (int i = 0; i < PLACES * PLATES && device; i++) {
        SDL_ReleaseGPUTexture(device, textures[i / PLATES][i % PLATES]);
        textures[i / PLATES][i % PLATES] = NULL;
    }
    for (int i = 0; i < SHEET_COUNT; i++) {
        SDL_DestroyTexture(sheets[i]);
        sheets[i] = NULL;
    }
    SDL_DestroyTexture(screen);
    SDL_DestroyTexture(spot);
    screen = spot = NULL;
    if (device) {
        SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
        SDL_ReleaseGPUSampler(device, sampler);
    }
    pipeline = NULL;
    sampler = NULL;
    stbi_image_free(things);
    things = NULL;
    for (int i = 0; i < PLACES; i++) {
        stbi_image_free(depths[i].pixels);
        depths[i].pixels = NULL;
    }
}

bool scene_moves(void)
{
    return device != NULL;
}

/* The shader's `towards * (depth - 0.5) * ...`, in pixels of the stage. */
SDL_FPoint scene_shift(const SceneState *state, float x, float y)
{
    float near = 0;

    if (state->place == PLACE_GROVE && !depths[PLACE_GROVE].pixels)
        depths[PLACE_GROVE].pixels = read_picture(ART_GROVE_DEPTH_JPG, 1, &depths[PLACE_GROVE].w, &depths[PLACE_GROVE].h);
    if (device && depths[state->place].pixels && state->sway > 0) {
        const int w = depths[state->place].w, h = depths[state->place].h;
        const int column = SDL_clamp((int)(x * w / STAGE_W), 0, w - 1), row = SDL_clamp((int)(y * h / STAGE_H), 0, h - 1);

        near = state->sway * (depths[state->place].pixels[row * w + column] / 255.0f - 0.5f);
    }
    return (SDL_FPoint){ -(state->x / STAGE_W - 0.5f) * near * 0.013f * STAGE_W, -(state->y / STAGE_H - 0.5f) * near * 0.010f * STAGE_H };
}

TableThing scene_thing_at(const SceneState *state, float x, float y)
{
    const SDL_FPoint shift = scene_shift(state, x, y);

    x -= shift.x;
    y -= shift.y;
    if (!things || state->place != PLACE_TABLE || x < 0 || y < 0 || x >= STAGE_W || y >= STAGE_H)
        return THING_NONE;
    return (TableThing)(things[(int)y * STAGE_W + (int)x] / 20);
}

SDL_FPoint scene_thing_middle(TableThing thing)
{
    static SDL_FPoint middles[THING_COUNT];
    static bool known;

    if (!known && things) {
        double x[THING_COUNT] = { 0 }, y[THING_COUNT] = { 0 };
        int seen[THING_COUNT] = { 0 };

        for (int i = 0; i < STAGE_W * STAGE_H; i++) {
            const int number = things[i] / 20;

            if (!number || number >= THING_COUNT)
                continue;
            x[number] += i % STAGE_W;
            y[number] += i / STAGE_W;
            seen[number]++;
        }
        for (int i = 0; i < THING_COUNT; i++)
            if (seen[i])
                middles[i] = (SDL_FPoint){ (float)(x[i] / seen[i]), (float)(y[i] / seen[i]) };
        known = true;
    }
    return middles[thing];
}

SDL_Texture *scene_sheet(SceneSheet sheet)
{
    if (sheet != SHEET_BOARDS)
        return sheets[sheet];
    take_boards(true);
    return boards.textures[picture_w * 4 > STAGE_W * 5 ? BOARDS_FULL : BOARDS_HALF];
}

static bool fit_picture(int w, int h)
{
    if (picture && w == picture_w && h == picture_h)
        return true;
    drop_picture();
    picture_w = w;
    picture_h = h;
    if (device) {
        const SDL_GPUTextureCreateInfo info = {
            .type = SDL_GPU_TEXTURETYPE_2D, .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
            .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET,
            .width = (Uint32)w, .height = (Uint32)h, .layer_count_or_depth = 1, .num_levels = 1
        };
        const SDL_PropertiesID properties = SDL_CreateProperties();

        target = SDL_CreateGPUTexture(device, &info);
        SDL_SetNumberProperty(properties, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_RGBA32);
        SDL_SetNumberProperty(properties, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, w);
        SDL_SetNumberProperty(properties, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, h);
        SDL_SetPointerProperty(properties, SDL_PROP_TEXTURE_CREATE_GPU_TEXTURE_POINTER, target);
        picture = target ? SDL_CreateTextureWithProperties(renderer, properties) : NULL;
        SDL_DestroyProperties(properties);
    } else {
        picture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
    }
    SDL_SetTextureBlendMode(picture, SDL_BLENDMODE_NONE);
    return picture != NULL;
}

static void light_on_card(const SceneState *state)
{
    const short *outline = thing_outlines[state->thing];
    const float uniforms[20] = {
        state->time, state->lamp, state->place == PLACE_GROVE, state->way, state->x, state->y, (float)state->thing, state->glow,
        state->sway, 0, 0, 0, outline[0], outline[1], outline[2], outline[3], outline[4], outline[5], OUTLINES_W, OUTLINES_H
    };
    const SDL_GPUColorTargetInfo output = {
        .texture = target, .load_op = SDL_GPU_LOADOP_DONT_CARE, .store_op = SDL_GPU_STOREOP_STORE, .cycle = true
    };
    SDL_GPUCommandBuffer *commands;
    SDL_GPUTextureSamplerBinding bindings[PLATES];
    SDL_GPURenderPass *pass;

    take_grove(state->place == PLACE_GROVE);
    commands = SDL_AcquireGPUCommandBuffer(device);
    if (!commands)
        return;
    for (int i = 0; i < PLATES; i++)
        bindings[i] = (SDL_GPUTextureSamplerBinding){
            textures[textures[state->place][i] ? state->place : PLACE_TABLE][i], sampler
        };
    pass = SDL_BeginGPURenderPass(commands, &output, 1, NULL);
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    SDL_BindGPUFragmentSamplers(pass, 0, bindings, PLATES);
    SDL_PushGPUFragmentUniformData(commands, 0, uniforms, sizeof uniforms);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
    SDL_SubmitGPUCommandBuffer(commands);
}

static float smooth_step(float from, float to, float x)
{
    const float t = SDL_clamp((x - from) / (to - from), 0.0f, 1.0f);

    return t * t * (3 - 2 * t);
}

/* From the light in a picture of STAGE_W x STAGE_H to what is shown; `developed` has 4096 steps up to 8. */
static unsigned char develop(float light)
{
    static unsigned char developed[4096];

    if (!developed[4095])
        for (int i = 0; i < 4096; i++) {
            const float x = i / 512.0f, c = SDL_clamp(x * (2.51f * x + 0.03f) / (x * (2.43f * x + 0.59f) + 0.14f), 0.0f, 1.0f);

            developed[i] = (unsigned char)(255 * (c <= 0.0031308f ? c * 12.92f : 1.055f * powf(c, 1 / 2.4f) - 0.055f) + 0.5f);
        }
    return developed[(int)SDL_clamp(light * 512, 0.0f, 4095.0f)];
}

/* The shader's light without what moves, for computers whose processor has to do it. */
static void still_light(const SceneState *state, unsigned char *out)
{
    const float strengths[3] = {
        (float)atof(MOON_SCALE) * (0.62f + 1.7f * (1 - state->lamp)), (float)atof(LAMP_SCALE) * state->lamp,
        (float)atof(FIRE_SCALE) * 0.66f
    };
    static unsigned char *all_layers[PLACES][3], *way;
    static int all_widths[PLACES][3], all_heights[PLACES][3];
    static float linear[256];
    unsigned char **layers = all_layers[state->place];
    int *widths = all_widths[state->place], *heights = all_heights[state->place], w, h;
    const bool table = state->place == PLACE_TABLE;

    for (int i = 0; i < 3; i++)
        if (!layers[i] && !(layers[i] = read_picture(plates[state->place][i], 3, &widths[i], &heights[i])))
            return;
    if (!way && !(way = read_picture(ART_WAY_PNG, 3, &w, &h)))
        return;
    for (int i = 0; i < 256; i++)
        linear[i] = powf(i / 255.0f, 2.2f);
    for (int y = 0; y < STAGE_H; y++) {
        const float down = y / (float)STAGE_H - 0.5f;
        const float row = (1 + 1.15f * table * state->lamp * smooth_step(640, 1000, (float)y)) * 1.02f;

        for (int x = 0; x < STAGE_W; x++, out += 4) {
            const size_t at = (size_t)y * STAGE_W + x;
            const unsigned char *route = way + 3 * at;
            const float across = x / (float)STAGE_W - 0.5f, edge = row * (1 - 0.55f * (across * across + down * down));
            const float red = 0.93f * table * SDL_max(route[1] / 255.0f <= state->way ? route[0] : 0, state->way >= 0.99f ? route[2] : 0) / 255;
            const float lit = 1 + 0.6f * (state->thing && things[at] == 20 * state->thing);
            float c[3] = { 0, 0, 0 };

            for (int i = 0; i < 3; i++) {
                const unsigned char *from = layers[i] + 3 * ((size_t)(y * heights[i] / STAGE_H) * widths[i] + x * widths[i] / STAGE_W);

                for (int k = 0; k < 3; k++)
                    c[k] += linear[from[k]] * strengths[i];
            }
            for (int k = 0; k < 3; k++) {
                static const float ink[3] = { 0.55f, 0.058f, 0.020f };

                out[k] = develop((c[k] * (1 - red) + ink[k] * SDL_max(c[0], 0.05f) * red) * lit * edge);
            }
            out[3] = 255;
        }
    }
}

static void light_on_processor(const SceneState *state)
{
    static SceneState shown;
    static SDL_Texture *shown_in;
    const SceneState now = {
        .place = state->place, .lamp = roundf(state->lamp * 4) / 4, .way = roundf(state->way * 50) / 50, .thing = state->thing
    };
    SDL_Surface *full, *fitting;

    if (shown_in == picture && !memcmp(&now, &shown, sizeof now))
        return;
    shown = now;
    shown_in = picture;
    full = SDL_CreateSurface(STAGE_W, STAGE_H, SDL_PIXELFORMAT_RGBA32);
    if (!full)
        return;
    still_light(&now, full->pixels);
    fitting = SDL_ScaleSurface(full, picture_w, picture_h, SDL_SCALEMODE_LINEAR);
    if (fitting)
        SDL_UpdateTexture(picture, NULL, fitting->pixels, fitting->pitch);
    SDL_DestroySurface(fitting);
    SDL_DestroySurface(full);
}

static float part(float x)
{
    return x - floorf(x);
}

/* The same for the same number. */
static float chance(int number)
{
    return part(sinf(number * 127.1f) * 43758.547f);
}

static void draw_spot(const SDL_FRect *stage, float x, float y, float size, const SDL_FColor *colour, float light)
{
    const float scale = stage->w / STAGE_W;
    const SDL_FRect at = { stage->x + (x - size) * scale, stage->y + (y - size) * scale, 2 * size * scale, 2 * size * scale };

    SDL_SetTextureColorModFloat(spot, colour->r, colour->g, colour->b);
    SDL_SetTextureAlphaModFloat(spot, SDL_clamp(light, 0.0f, 1.0f));
    SDL_RenderTexture(renderer, spot, NULL, &at);
}

/* Fireflies in the leaves, moths around the lamp and dust in its light. Where each one is follows from the time. */
static void draw_life(const SceneState *state, const SDL_FRect *stage)
{
    enum { MOTHS = 3, DUST = 22, SPARKS = 7 };
    static const SDL_FColor ember = { 1, 0.42f, 0.10f, 1 };
    static const SDL_FColor green = { 0.72f, 1, 0.35f, 1 }, pale = { 1, 0.84f, 0.6f, 1 }, warm = { 1, 0.74f, 0.42f, 1 };
    static const struct { float lamp_x, lamp_y, flies_y, flies_h; int flies, dust; } lives[PLACES] = {
        { 1131, 118, 80, 60, 9, DUST }, { 1190, 1010, 420, 520, 26, 0 }
    };
    const float t = state->time;

    for (int i = 0; i < lives[state->place].flies; i++) {
        const float pace = 0.6f + chance(i), x = 1920 * chance(i + 20) + 70 * sinf(t * 0.21f * pace + i * 2.4f);
        const float y = lives[state->place].flies_y + lives[state->place].flies_h * chance(i + 40) + 46 * sinf(t * 0.33f * pace + i);

        draw_spot(stage, x, y, state->place == PLACE_TABLE ? 8 : 4 + 6 * chance(i + 160), &green, SDL_max(0.0f, sinf(t * 1.1f * pace + i * 1.9f)));
    }
    for (int i = 0; i < MOTHS; i++) {
        const float turn = t * (1.7f + 0.6f * i) + i * 2.1f, reach = 62 + 30 * i;

        draw_spot(stage, lives[state->place].lamp_x + cosf(turn) * reach * (1 + 0.3f * sinf(turn * 2.7f)),
                  lives[state->place].lamp_y + sinf(turn * 1.3f) * reach * 0.6f, 10, &pale, state->lamp * (0.45f + 0.45f * fabsf(sinf(t * 23 + i))));
    }
    for (int i = 0; i < lives[state->place].dust; i++) {
        const float age = part(t / (6 + 5 * chance(i + 60)) + chance(i + 80));

        draw_spot(stage, 640 + 900 * chance(i + 100) + 40 * sinf(t * 0.4f + i), 620 - 300 * chance(i + 120) - 60 * age,
                  2 + 2 * chance(i + 140), &warm, state->lamp * 0.5f * sinf(age * SDL_PI_F));
    }
    /* From the edge that still burns, each on a way of its own and with a pause after it. */
    for (int i = 0; state->place == PLACE_TABLE && i < SPARKS; i++) {
        const float turns = t / (2.6f + 2 * chance(i + 180)) + chance(i + 200), age = part(turns) * 1.7f;
        const float from = chance(i + 220 + 7 * ((int)turns % 31));

        if (age < 1)
            draw_spot(stage, 1735 + 130 * from + 26 * sinf(age * 5 + i) * age, 880 + 55 * from - 130 * age, 3.5f - 1.5f * age, &ember,
                      (1 - age) * (0.6f + 0.4f * sinf(t * 31 + i)));
    }
}

void scene_draw(const SceneState *state, const SDL_FRect *stage)
{
    if (!fit_picture((int)stage->w, (int)stage->h))
        return;
    take_boards(false);
    if (device)
        light_on_card(state);
    else
        light_on_processor(state);
    SDL_RenderTexture(renderer, picture, NULL, stage);
    if (device)
        draw_life(state, stage);
}

bool scene_film(SceneFilm film, int number, float light, const SDL_FRect *stage)
{
    static const unsigned char *shown;
    const unsigned char *data = number >= 0 && number < films[film].count ? films[film].data[number] : NULL;

    if (!data)
        return false;
    if (data != shown || !screen) {
        int w, h;
        unsigned char *pixels = stbi_load_from_memory(data, (int)(films[film].data[number + 1] - data), &w, &h, &(int){ 0 }, 4);

        if (!pixels)
            return false;
        if (!screen)
            screen = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, w, h);
        SDL_SetTextureBlendMode(screen, SDL_BLENDMODE_NONE);
        SDL_UpdateTexture(screen, NULL, pixels, 4 * w);
        stbi_image_free(pixels);
        shown = data;
    }
    SDL_SetTextureColorModFloat(screen, light, light, light);
    SDL_RenderTexture(renderer, screen, NULL, stage);
    return true;
}
