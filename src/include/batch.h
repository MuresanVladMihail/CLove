/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include <stdbool.h>

#include "gl.h"
#include "vector.h"
#include "quad.h"
#include "image.h"
#include "vertex.h"

/* CLove's values, the graphics backend's clove_gfx_usage in the same order. */
typedef enum {
    graphics_BatchUsage_static = 0,
    graphics_BatchUsage_dynamic = 1,
    graphics_BatchUsage_stream = 2
} graphics_BatchUsage;

struct clove_gfx_buffer;
struct clove_gfx_backend;

typedef struct {
    graphics_Image const *texture;
    graphics_Vertex *vertexData;
    int maxCount;
    int insertPos;
    bool dirty;
    bool bound;
    vec4 color;
    bool colorSet;
    bool colorUsed;
    graphics_BatchUsage usage;
    /* The vertices: the backend's buffer, its GL name for the raw-GL draws
     * of phase 0c (bridge: until 0c step 8), and the vertex array that draws
     * them with the shared index buffer. */
    struct clove_gfx_buffer *vertices;
    const struct clove_gfx_backend *gfx; /* the backend that made the buffer */
    GLuint vbo;
    GLuint vao;
} graphics_Batch;


void graphics_batch_init(void);

void graphics_Batch_new(graphics_Batch *batch, graphics_Image const *texture, size_t maxSize,
                        graphics_BatchUsage usage);

int graphics_Batch_add(graphics_Batch *batch, graphics_Quad const *q, float x, float y, float r, float sx, float sy,
                       float ox, float oy, float kx, float ky);

void graphics_Batch_draw(graphics_Batch *batch, float x, float y, float r, float sx, float sy, float ox, float oy,
                         float kx, float ky);

void graphics_Batch_bind(graphics_Batch *batch);

void graphics_Batch_unbind(graphics_Batch *batch);

void graphics_Batch_flush(graphics_Batch *batch);

void graphics_Batch_clear(graphics_Batch *batch);

void graphics_Batch_setBufferSizeClearing(graphics_Batch *batch, int newsize);

void graphics_Batch_setColor(graphics_Batch *batch, float r, float g, float b, float a);

void graphics_Batch_clearColor(graphics_Batch *batch);

void graphics_Batch_changeBufferSize(graphics_Batch *batch, int newSize);

void graphics_Batch_set(graphics_Batch *batch, int id, graphics_Quad const *q, float x, float y, float r, float sx,
                        float sy, float ox, float oy, float kx, float ky);

void graphics_Batch_free(graphics_Batch *batch);

void graphics_Batch_shutdown();


