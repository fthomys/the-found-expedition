#include "vertices.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "commands.h"
#include "guest.h"

/* SET_VERTEX_DATA_ARRAY_FORMAT's types. */
enum { TYPE_D3DCOLOR = 0, TYPE_SHORT_NORMALIZED = 1, TYPE_FLOAT = 2, TYPE_BYTE = 4,
       TYPE_SHORT = 5, TYPE_PACKED = 6 };
/* Size 7 of a float is x, y and w. */
enum { SIZE_XYW = 7 };

enum { POINTS = 1, LINES, LINE_LOOP, LINE_STRIP, TRIANGLES, TRIANGLE_STRIP, TRIANGLE_FAN,
       QUADS, QUAD_STRIP, POLYGON };

typedef struct {
    const uint8_t *data;        /* of vertex 0, or the one value for all */
    uint32_t stride;
    uint32_t type, size;
    uint32_t bytes;             /* on the card */
} Source;

static uint32_t guest_bytes(uint32_t type, uint32_t size)
{
    switch (type) {
    case TYPE_D3DCOLOR: case TYPE_PACKED: return 4;
    case TYPE_SHORT_NORMALIZED: case TYPE_SHORT: return 2 * size;
    case TYPE_BYTE: return size;
    default: return 4 * (size == SIZE_XYW ? 3 : size);
    }
}

static SDL_GPUVertexElementFormat card_format(const Source *source, uint32_t *bytes)
{
    static const SDL_GPUVertexElementFormat floats[5] = {
        SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT,
        SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
        SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4
    };
    uint32_t count = source->size > 4 ? 4 : source->size;

    switch (source->type) {
    case TYPE_D3DCOLOR:
    case TYPE_BYTE:
        *bytes = 4;
        return SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM;
    case TYPE_SHORT_NORMALIZED:
        *bytes = 8;
        return SDL_GPU_VERTEXELEMENTFORMAT_SHORT4_NORM;
    case TYPE_PACKED:
        count = 3;
        break;
    }
    *bytes = 4 * count;
    return floats[count];
}

static void convert(const Source *source, uint8_t *out, const uint8_t *in)
{
    switch (source->type) {
    case TYPE_D3DCOLOR:         /* blue in the low byte */
        out[0] = in[2];
        out[1] = in[1];
        out[2] = in[0];
        out[3] = in[3];
        break;
    case TYPE_BYTE: {
        uint8_t value[4] = { 0, 0, 0, 255 };

        memcpy(value, in, source->size);
        memcpy(out, value, 4);
        break;
    }
    case TYPE_SHORT_NORMALIZED: {
        int16_t value[4] = { 0, 0, 0, 32767 };

        memcpy(value, in, 2 * source->size);
        memcpy(out, value, 8);
        break;
    }
    case TYPE_SHORT: {
        int16_t value[4];
        float converted[4];

        memcpy(value, in, 2 * source->size);
        for (uint32_t i = 0; i < source->size; i++)
            converted[i] = value[i];
        memcpy(out, converted, 4 * source->size);
        break;
    }
    case TYPE_PACKED: {         /* 11, 11 and 10 bits, signed */
        uint32_t value;
        float normal[3];

        memcpy(&value, in, 4);
        normal[0] = (float)((int32_t)(value << 21) >> 21) / 1023.0f;
        normal[1] = (float)((int32_t)(value << 10) >> 21) / 1023.0f;
        normal[2] = (float)((int32_t)value >> 22) / 511.0f;
        memcpy(out, normal, 12);
        break;
    }
    default:
        if (source->size == SIZE_XYW) {
            memcpy(out, in, 8);
            memset(out + 8, 0, 4);
            memcpy(out + 12, in + 8, 4);
        } else {
            memcpy(out, in, source->bytes);
        }
        break;
    }
}

/* Where attribute `i` comes from. 0 when its memory cannot be read. */
static int find_source(const Nv2aRawBatch *batch, int i, uint32_t last, Source *source)
{
    const Nv2aAttribute *attribute = &batch->attributes[i];
    uint64_t size;

    if (!attribute->size) {
        *source = (Source){ (const uint8_t *)batch->values[i], 0, TYPE_FLOAT, 4, 0 };
        return 1;
    }
    source->stride = attribute->stride;
    source->type = attribute->type;
    source->size = attribute->size;
    if ((source->size > 4 && source->size != SIZE_XYW) || source->type == 3 || source->type > 6) {
        static int told;

        if (!told++)
            fprintf(stderr, "[GPU] vertex format type %u size %u is not supported\n",
                    source->type, source->size);
        return 0;
    }
    size = (uint64_t)last * source->stride + guest_bytes(source->type, source->size);
    if (batch->inline_data) {
        if (attribute->offset + size > batch->inline_bytes)
            return 0;
        source->data = (const uint8_t *)batch->inline_data + attribute->offset;
    } else {
        source->data = guest_memory(attribute->offset, size);
    }
    return source->data != NULL;
}

static uint32_t list_length(uint32_t primitive, uint32_t count, uint32_t *type)
{
    *type = primitive == POINTS ? SDL_GPU_PRIMITIVETYPE_POINTLIST
          : primitive <= LINE_STRIP ? SDL_GPU_PRIMITIVETYPE_LINELIST
                                    : SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    switch (primitive) {
    case POINTS:         return count;
    case LINES:          return count / 2 * 2;
    case LINE_LOOP:      return count < 2 ? 0 : 2 * count;
    case LINE_STRIP:     return count < 2 ? 0 : 2 * (count - 1);
    case TRIANGLES:      return count / 3 * 3;
    case TRIANGLE_STRIP:
    case TRIANGLE_FAN:
    case POLYGON:        return count < 3 ? 0 : 3 * (count - 2);
    case QUADS:          return count / 4 * 6;
    case QUAD_STRIP:     return count < 4 ? 0 : (count - 2) / 2 * 6;
    default:             return 0;
    }
}

/* Which vertex of the batch entry `i` of the list is. */
static uint32_t list_entry(uint32_t primitive, uint32_t count, uint32_t i)
{
    static const uint8_t quad[6] = { 0, 1, 2, 0, 2, 3 }, quad_strip[6] = { 0, 1, 3, 0, 3, 2 };
    uint32_t triangle = i / 3, corner = i % 3;

    switch (primitive) {
    case LINE_LOOP:      return (i / 2 + i % 2) % count;
    case LINE_STRIP:     return i / 2 + i % 2;
    case TRIANGLE_STRIP: /* every second triangle is wound the other way round */
        return triangle + (triangle & 1 && corner < 2 ? 1 - corner : corner);
    case TRIANGLE_FAN:
    case POLYGON:        return corner ? triangle + corner : 0;
    case QUADS:          return i / 6 * 4 + quad[i % 6];
    case QUAD_STRIP:     return i / 6 * 2 + quad_strip[i % 6];
    default:             return i;
    }
}

int vertices_write(const Nv2aRawBatch *batch, uint32_t inputs, PipelineState *state,
                   VertexRange *range)
{
    uint32_t first = UINT32_MAX, last = 0, count, length = 0;
    Source sources[16];
    uint8_t *vertices;
    void *indices;
    int gather;

    range->index_count = list_length(batch->primitive, batch->count, &state->primitive);
    if (!range->index_count)
        return 0;
    for (uint32_t i = 0; i < batch->count; i++) {
        uint32_t index = batch->indices[i];

        first = index < first ? index : first;
        last = index > last ? index : last;
    }
    /* Few vertices spread over a large buffer are collected one by one. */
    gather = last - first > 4 * batch->count + 64;
    count = gather ? batch->count : last - first + 1;
    range->wide = count > 65536;

    for (int i = 0; i < 16; i++) {
        if (!(inputs & 1u << i))
            continue;
        if (!find_source(batch, i, last, &sources[length]))
            return 0;
        state->attribute[length].location = (uint32_t)i;
        state->attribute[length].format = card_format(&sources[length], &sources[length].bytes);
        state->attribute[length].offset = state->stride;
        state->stride += sources[length].bytes;
        length++;
    }
    state->attribute_count = length;
    if (!length || !commands_reserve(count * state->stride,
                                     range->index_count * (range->wide ? 4u : 2u)))
        return 0;

    vertices = commands_vertex_room(count * state->stride, &range->vertex_offset);
    for (uint32_t i = 0; i < length; i++) {
        const Source *source = &sources[i];
        uint8_t *out = vertices + state->attribute[i].offset;

        for (uint32_t v = 0; v < count; v++, out += state->stride)
            convert(source, out, source->data + (size_t)(gather ? batch->indices[v] : first + v)
                                                * source->stride);
    }

    indices = commands_index_room(range->index_count * (range->wide ? 4u : 2u),
                                  &range->index_offset);
    for (uint32_t i = 0; i < range->index_count; i++) {
        uint32_t entry = list_entry(batch->primitive, batch->count, i);
        uint32_t index = gather ? entry : batch->indices[entry] - first;

        if (range->wide)
            ((uint32_t *)indices)[i] = index;
        else
            ((uint16_t *)indices)[i] = (uint16_t)index;
    }
    return 1;
}

int vertices_span(const Nv2aRawBatch *batch, int axis, float *low, float *high)
{
    uint32_t last = 0;
    Source source;

    for (uint32_t i = 0; i < batch->count; i++)
        last = batch->indices[i] > last ? batch->indices[i] : last;
    if (!batch->count || !find_source(batch, 0, last, &source) || source.type != TYPE_FLOAT)
        return 0;
    for (uint32_t i = 0; i < batch->count; i++) {
        float x;

        memcpy(&x, source.data + (size_t)batch->indices[i] * source.stride + 4 * axis, sizeof x);
        *low = i && *low < x ? *low : x;
        *high = i && *high > x ? *high : x;
    }
    return 1;
}

/* What the card hands the program for this element. */
static void read_input(const Source *source, const uint8_t *in, float out[4])
{
    uint8_t card[16];
    int16_t shorts[4];

    convert(source, card, in);
    switch (source->type) {
    case TYPE_D3DCOLOR:
    case TYPE_BYTE:
        for (int i = 0; i < 4; i++)
            out[i] = card[i] / 255.0f;
        return;
    case TYPE_SHORT_NORMALIZED:
        memcpy(shorts, card, sizeof shorts);
        for (int i = 0; i < 4; i++)
            out[i] = fmaxf(shorts[i] / 32767.0f, -1.0f);
        return;
    }
    out[0] = out[1] = out[2] = 0.0f;
    out[3] = 1.0f;
    memcpy(out, card, source->bytes);
}

int vertices_each(const Nv2aRawBatch *batch, uint32_t inputs,
                  void (*each)(const float in[16][4], void *context), void *context)
{
    Source sources[16];
    float in[16][4] = { { 0.0f } };
    uint32_t last = 0;

    if (!batch->count)
        return 0;
    for (uint32_t i = 0; i < batch->count; i++)
        last = batch->indices[i] > last ? batch->indices[i] : last;
    for (int i = 0; i < 16; i++) {
        if (!(inputs & 1u << i))
            continue;
        if (!find_source(batch, i, last, &sources[i]))
            return 0;
        card_format(&sources[i], &sources[i].bytes);
    }
    for (uint32_t entry = 0; entry < batch->count; entry++) {
        for (int i = 0; i < 16; i++)
            if (inputs & 1u << i)
                read_input(&sources[i], sources[i].data
                           + (size_t)batch->indices[entry] * sources[i].stride, in[i]);
        each(in, context);
    }
    return 1;
}
