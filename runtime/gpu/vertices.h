#ifndef FE_GPU_VERTICES_H
#define FE_GPU_VERTICES_H

#include <SDL3/SDL_gpu.h>

#include "nv2a_backend.h"
#include "pipelines.h"

typedef struct {
    uint32_t vertex_offset, index_offset, index_count;
    int wide;                   /* 32-bit indices */
} VertexRange;

/* Copies a batch's vertices and indices to the card: one tightly packed
 * stream with the attributes in `inputs`, and a list of points, lines or
 * triangles. Fills the vertex part of the pipeline. 0 when there is nothing
 * to draw. May flush; after it nothing else may until the draw is recorded. */
int vertices_write(const Nv2aRawBatch *batch, uint32_t inputs, PipelineState *state,
                   VertexRange *range);

/* From where to where attribute 0 goes along x (axis 0) or y (1). 0 when it is
 * not made of floats. */
int vertices_span(const Nv2aRawBatch *batch, int axis, float *low, float *high);

/* Calls `each` for every vertex the batch draws, with the inputs in `inputs` as
 * the program reads them. 0 when they cannot be read. */
int vertices_each(const Nv2aRawBatch *batch, uint32_t inputs,
                  void (*each)(const float in[16][4], void *context), void *context);

#endif
