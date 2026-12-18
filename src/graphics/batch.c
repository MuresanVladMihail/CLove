/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include <stdlib.h>
#include <stddef.h>

#include "../include/utils.h"
#include "../include/batch.h"
#include "../include/graphics.h"
#include "backend/backend.h"
#include "backend/gl/gl_bridge.h" /* bridge: until 0c step 8 (the buffers' GL names) */

/* A sprite is a quad: four vertices, two triangles of six indices; the
 * shared index buffer grows in steps of INDEX_GRANULE quads. A vertex is a
 * vec2 position, a vec2 uv and a vec4 colour. */
enum { QUAD_VERTICES = 4, QUAD_INDICES = 6, INDEX_GRANULE = 128, COLOR_FLOATS = 4 };

/* A quad's triangles: corners 0, 1, 2 and 2, 1, 3. */
static const uint32_t QUAD_ORDER[QUAD_INDICES] = {0, 1, 2, 2, 1, 3};

/* The vertex array of a batch reads `vbo` with the layout of graphics_Vertex
 * (the shaders' vPos, vUV and vColor). */
static void graphics_Batch_attributes(GLuint vbo) {
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(graphics_Vertex),
                          (void *)offsetof(graphics_Vertex, pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(graphics_Vertex),
                          (void *)offsetof(graphics_Vertex, uv));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, COLOR_FLOATS, GL_FLOAT, GL_FALSE, sizeof(graphics_Vertex),
                          (void *)offsetof(graphics_Vertex, color));
}

static struct {
    /* The index buffer every batch shares, the backend's, and its GL name. */
    struct clove_gfx_buffer *indices;
    GLuint ibo;
    uint32_t *sharedIndexBufferData;
    int indexBufferSize;
    mat4x4 tr2d;
    mat3x3 transform;
} moduleData;

static void graphics_Batch_uploadIfDirty(graphics_Batch *batch);

static void graphics_batch_makeIndexBuffer(int quadCount) {
    if (quadCount <= moduleData.indexBufferSize) {
        return;
    }

    // Round up to multiple of 128
    quadCount = (quadCount + INDEX_GRANULE - 1) / INDEX_GRANULE * INDEX_GRANULE;

    // 32-bit indices. They used to be uint16_t, and a quad's first vertex is
    // 4 * i -- so from quad 16384 on, the index wrapped and every sprite past
    // that drew another sprite's geometry. A batch simply could not hold more
    // than 16384 quads, silently.
    size_t indexCount = (size_t)quadCount * QUAD_INDICES;
    size_t sizeBytes = indexCount * sizeof(uint32_t);

    uint32_t *newData = realloc(moduleData.sharedIndexBufferData, sizeBytes);
    if (!newData) {
        return;
    }

    moduleData.sharedIndexBufferData = newData;
    for (int i = moduleData.indexBufferSize; i < quadCount; ++i) {
        uint32_t base = (uint32_t)i * QUAD_VERTICES;
        size_t at = (size_t)i * QUAD_INDICES;
        for (int k = 0; k < QUAD_INDICES; k++) {
            moduleData.sharedIndexBufferData[at + k] = base + QUAD_ORDER[k];
        }
    }

    /* Grown: a new buffer in place of the old one (the backend's index
     * buffers are bound with its vertex array, as master bound the default
     * one). Every batch draw binds the shared buffer itself. */
    if (!clove_gfx) {
        return;
    }
    struct clove_gfx_buffer *indices =
        clove_gfx->buffer_new(CLOVE_GFX_BUFFER_INDEX, CLOVE_GFX_USAGE_STATIC, sizeBytes,
                              moduleData.sharedIndexBufferData);
    glBindVertexArray(0);
    if (!indices) {
        clove_error("Error: could not make the index buffer of %d quads\n", quadCount);
        return;
    }
    clove_gfx->buffer_free(moduleData.indices);
    moduleData.indices = indices;
    moduleData.ibo = clove_gfx_gl_buffer_name(indices); /* bridge: until 0c step 8 */

    moduleData.indexBufferSize = quadCount;
}

/* Again after a shutdown: what an earlier start made is let go first. */
void graphics_batch_init(void) {
    graphics_Batch_shutdown();
    graphics_batch_makeIndexBuffer(INDEX_GRANULE);
}

/* A vertex buffer of `quads` quads, nothing in it yet; NULL without one
 * (none of 0 quads: Metal refuses an empty buffer). */
static struct clove_gfx_buffer *graphics_Batch_buffer(graphics_BatchUsage usage, size_t quads) {
    if (!clove_gfx || quads == 0) {
        return NULL;
    }
    return clove_gfx->buffer_new(CLOVE_GFX_BUFFER_VERTEX, (clove_gfx_usage)usage,
                                 QUAD_VERTICES * quads * sizeof(graphics_Vertex), NULL);
}

/* Grown or shrunk: a new buffer in place of the old one (master
 * re-specified the same buffer), and the vertex array pointed at it. When
 * the buffer or the CPU copy cannot be made the batch keeps the size it
 * had (emptied, as a resize empties it). */
void graphics_Batch_changeBufferSize(graphics_Batch *batch, int newSize) {
    batch->insertPos = 0;
    if (newSize < 0) {
        return;
    }
    graphics_Vertex *data = malloc(QUAD_VERTICES * (size_t)newSize * sizeof(graphics_Vertex) + 1);
    struct clove_gfx_buffer *vertices = graphics_Batch_buffer(batch->usage, (size_t)newSize);
    if (!data || (newSize > 0 && !vertices)) {
        clove_error("Error: could not resize a batch to %d sprites\n", newSize);
        free(data);
        if (vertices) {
            clove_gfx->buffer_free(vertices);
        }
        return;
    }
    free(batch->vertexData);
    batch->vertexData = data;
    if (batch->vertices && batch->gfx) {
        batch->gfx->buffer_free(batch->vertices);
    }
    batch->vertices = vertices;
    batch->gfx = vertices ? clove_gfx : NULL;
    batch->vbo = clove_gfx_gl_buffer_name(vertices); /* bridge: until 0c step 8 */
    glBindVertexArray(batch->vao);
    graphics_Batch_attributes(batch->vbo);
    glBindVertexArray(0);
    batch->maxCount = newSize;

    graphics_batch_makeIndexBuffer(newSize);
}

void graphics_Batch_new(graphics_Batch *batch, graphics_Image const *texture, size_t maxSize,
                        graphics_BatchUsage usage) {
    // Safety: make sure the shared index buffer is created before any batch VAO tries to reference
    // it (graphics_batch_makeIndexBuffer() below grows it to this batch's size).
    batch->texture = texture;
    batch->vertexData = malloc(QUAD_VERTICES * maxSize * sizeof(graphics_Vertex));
    batch->maxCount = maxSize;
    batch->insertPos = 0;
    batch->dirty = false;
    batch->usage = usage;

    graphics_batch_makeIndexBuffer(maxSize);

    batch->vertices = graphics_Batch_buffer(usage, maxSize);
    batch->gfx = batch->vertices ? clove_gfx : NULL;
    batch->vbo = clove_gfx_gl_buffer_name(batch->vertices); /* bridge: until 0c step 8 */

    glGenVertexArrays(1, &batch->vao);
    glBindVertexArray(batch->vao);
    graphics_Batch_attributes(batch->vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, moduleData.ibo);
    glBindVertexArray(0);

    batch->bound = false;
    batch->colorSet = false;
    batch->colorUsed = false;
    batch->color.x = batch->color.y = batch->color.z = batch->color.w = 1.0f;
}

static const vec2 batchQuadPts[QUAD_VERTICES] = {
    {0.0f, 0.0f}, {0.0f, 1.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}};

/* The quad's uv from its corner: q's x or x + w, y or y + h. */
static void graphics_Batch_uv(graphics_Vertex *v, graphics_Quad const *q) {
    for (int i = 0; i < QUAD_VERTICES; ++i) {
        v[i].uv.x = batchQuadPts[i].x > 0.0f ? q->x + q->w : q->x;
        v[i].uv.y = batchQuadPts[i].y > 0.0f ? q->y + q->h : q->y;
    }
}

int graphics_Batch_add(graphics_Batch *batch, graphics_Quad const *q, float x, float y, float r,
                       float sx, float sy, float ox, float oy, float kx, float ky) {
    if (batch->insertPos == batch->maxCount) {
        clove_error("[BATCH ADD] FAILED insertPos=%d max=%d\n", batch->insertPos, batch->maxCount);
        return -1;
    }

    m3x3_newTransform2d(&moduleData.transform, x, y, r, sx, sy, ox, oy, kx, ky,
                        q->w * batch->texture->width, q->h * batch->texture->height);

    graphics_Vertex *v = batch->vertexData + QUAD_VERTICES * batch->insertPos;

    for (int i = 0; i < QUAD_VERTICES; ++i) {
        m3x3_mulV2(&v[i].pos, &moduleData.transform, batchQuadPts + i);
        v[i].color = batch->color;
    }

    batch->colorUsed |= batch->colorSet;

    graphics_Batch_uv(v, q);

    batch->dirty = true;

    return batch->insertPos++;
}

void graphics_Batch_set(graphics_Batch *batch, int id, graphics_Quad const *q, float x, float y,
                        float r, float sx, float sy, float ox, float oy, float kx, float ky) {
    if (id < 0 || id >= batch->insertPos) /* a negative id wrote before vertexData */
        return;

    mat3x3 transform;
    m3x3_newTransform2d(&transform, x, y, r, sx, sy, ox, oy, kx, ky, q->w * batch->texture->width,
                        q->h * batch->texture->height);

    graphics_Vertex *v = batch->vertexData + QUAD_VERTICES * id;

    for (int i = 0; i < QUAD_VERTICES; ++i) {
        m3x3_mulV2(&v[i].pos, &transform, batchQuadPts + i);
        float *c = (float *)(&v[i].color);
        for (int j = 0; j < COLOR_FLOATS; ++j)
            c[j] = 1.0f;
    }

    graphics_Batch_uv(v, q);

    if (batch->bound) {
        batch->dirty = true;
    } else {
        if (clove_gfx) {
            clove_gfx->buffer_write(batch->vertices,
                                    (size_t)id * QUAD_VERTICES * sizeof(graphics_Vertex), v,
                                    QUAD_VERTICES * sizeof(graphics_Vertex), CLOVE_GFX_WRITE_KEEP);
        }
    }
}

static const graphics_Quad fullQuad = {0.0f, 0.0f, 1.0f, 1.0f};

void graphics_Batch_draw(graphics_Batch *batch, float x, float y, float r, float sx, float sy,
                         float ox, float oy, float kx, float ky) {
    /* Nothing to draw, or no buffers to draw from (none could be made, or
     * the shared index buffer could not grow to this many sprites). */
    if (batch->insertPos == 0 || !batch->vertices || !moduleData.indices)
        return;

    graphics_batch_makeIndexBuffer(batch->insertPos);
    if (moduleData.indexBufferSize < batch->insertPos)
        return; /* the indices could not grow: drawing would read past them */

    glBindVertexArray(batch->vao);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, moduleData.ibo);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, batch->texture->texID);

    graphics_Batch_uploadIfDirty(batch);

    m4x4_newTransform2d(&moduleData.tr2d, x, y, r, sx, sy, ox, oy, kx, ky);

    graphics_drawBatch(&fullQuad, &moduleData.tr2d, batch->insertPos * QUAD_INDICES, GL_TRIANGLES,
                       GL_UNSIGNED_INT, (float *)&batch->color, 1.0f, 1.0f);

    glBindVertexArray(0);
}

static void graphics_Batch_uploadIfDirty(graphics_Batch *batch) {
    if (!batch->dirty)
        return;

    /* DISCARD: fresh storage for the whole buffer, then the quads in use, so
     * no draw still queued on the old contents waits for this one (the
     * backend's orphaning; master's glBufferData(NULL) and SubData). */
    const size_t usedBytes = QUAD_VERTICES * (size_t)batch->insertPos * sizeof(graphics_Vertex);
    if (clove_gfx) {
        clove_gfx->buffer_write(batch->vertices, 0, batch->vertexData, usedBytes,
                                CLOVE_GFX_WRITE_DISCARD);
    }

    batch->dirty = false;
}

void graphics_Batch_bind(graphics_Batch *batch) { batch->bound = true; }

void graphics_Batch_clear(graphics_Batch *batch) {
    batch->insertPos = 0;
    batch->colorUsed = false;
    batch->dirty = false;
}

void graphics_Batch_flush(graphics_Batch *batch) { graphics_Batch_uploadIfDirty(batch); }

void graphics_Batch_unbind(graphics_Batch *batch) {
    if (!batch->bound)
        return;
    graphics_Batch_flush(batch);
    batch->bound = false;
}

void graphics_Batch_setColor(graphics_Batch *batch, float r, float g, float b, float a) {
    batch->color.x = r;
    batch->color.y = g;
    batch->color.z = b;
    batch->color.w = a;
    batch->colorSet = true;
}

void graphics_Batch_clearColor(graphics_Batch *batch) {
    batch->color.x = 1.0f;
    batch->color.y = 1.0f;
    batch->color.z = 1.0f;
    batch->color.w = 1.0f;
    batch->colorSet = false;
}

void graphics_Batch_free(graphics_Batch *batch) {
    // NOTE: batch->texture is a BORROWED reference (passed into
    // graphics_Batch_new, owned by the image it came from). It must NOT be
    // freed here — doing so double-freed the image's graphics_Image, since
    // the image's own destructor (the fhapi image onFree callback) frees it.
    if (batch->vao != 0 && clove_gfx) { /* no GL for it after a shutdown */
        glDeleteVertexArrays(1, &batch->vao);
    }
    batch->vao = 0;
    if (batch->vertices != NULL && batch->gfx) {
        batch->gfx->buffer_free(batch->vertices); /* without GL after a shutdown */
    }
    batch->vertices = NULL;
    batch->gfx = NULL;
    batch->vbo = 0;

    CLOVE_SAFE_FREE(batch->vertexData);
}

void graphics_Batch_shutdown() {
    if (moduleData.indices && clove_gfx) {
        clove_gfx->buffer_free(moduleData.indices);
    }
    moduleData.indices = NULL;
    moduleData.ibo = 0;
    CLOVE_SAFE_FREE(moduleData.sharedIndexBufferData);
    moduleData.indexBufferSize = 0;
}
