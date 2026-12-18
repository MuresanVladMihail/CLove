/*
#   clove
#
#   Copyright (C) 2017-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include "../include/mesh.h"
#include "../include/geometry.h"
#include "../include/utils.h"
#include "backend/backend.h"
#include <stdlib.h>

/* `bytes` from `data` into *buffer: written over the old contents (fresh
 * storage, DISCARD) when it is the same size, else a new buffer in its
 * place, as master's glBufferData(GL_DYNAMIC_DRAW) re-specified it; *had
 * follows. No bytes, no buffer (Metal refuses an empty one). An
 * index buffer is bound with the backend's vertex array, as master bound the
 * default one for it. False, with no buffer left, when one could not be
 * made: the mesh then draws nothing rather than read past a smaller one. */
static bool graphics_Mesh_upload(graphics_Mesh *mesh, struct clove_gfx_buffer **buffer,
                                 clove_gfx_buffer_kind kind, const void *data, size_t bytes,
                                 size_t *had) {
    if (!clove_gfx) {
        return false;
    }
    if (*buffer && *had == bytes && bytes > 0 && mesh->gfx == clove_gfx) {
        clove_gfx->buffer_write(*buffer, 0, data, bytes, CLOVE_GFX_WRITE_DISCARD);
        return true;
    }
    struct clove_gfx_buffer *made =
        bytes > 0 ? clove_gfx->buffer_new(kind, CLOVE_GFX_USAGE_DYNAMIC, bytes, data) : NULL;
    if (*buffer && mesh->gfx) {
        mesh->gfx->buffer_free(*buffer);
    }
    *buffer = made;
    *had = made ? bytes : 0;
    mesh->gfx = clove_gfx;
    if (bytes > 0 && !made) {
        clove_error("Error: could not make a mesh buffer of %lu bytes\n", (unsigned long)bytes);
        return false;
    }
    return true;
}

void graphics_Mesh_new(graphics_Mesh *mesh, int vertexCount, graphics_Vertex *vertices,
                       int indexCount, unsigned int *indices, graphics_MeshDrawMode drawMode) {
    mesh->image = NULL;
    mesh->drawMode = drawMode;
    mesh->vertices = mesh->indices = NULL;
    mesh->gfx = NULL;
    mesh->drawCount = 0;
    mesh->vertexBytes = mesh->indexBytes = 0;
    graphics_Mesh_setVertices(mesh, vertices, vertexCount);
    graphics_Mesh_setIndices(mesh, indices, indexCount);
}

/* With the backend that made the buffers: without GL after a shutdown. */
void graphics_Mesh_free(graphics_Mesh *mesh) {
    if (mesh->gfx) {
        mesh->gfx->buffer_free(mesh->indices);
        mesh->gfx->buffer_free(mesh->vertices);
    }
    mesh->gfx = NULL;
    mesh->indices = mesh->vertices = NULL;
    mesh->drawCount = 0;
}

void graphics_Mesh_setTexture(graphics_Mesh *mesh, graphics_Image *image) {
    mesh->image = image;
}

void graphics_Mesh_setVertices(graphics_Mesh *mesh, graphics_Vertex *vertices, int vertexCount) {
    size_t bytes = vertexCount > 0 ? (size_t)vertexCount * sizeof(*vertices) : 0;
    bool ok = graphics_Mesh_upload(mesh, &mesh->vertices, CLOVE_GFX_BUFFER_VERTEX, vertices, bytes,
                                   &mesh->vertexBytes);
    mesh->vertexCount = ok && vertexCount > 0 ? vertexCount : 0;
}

/* A fan's indices as triangles: (i0, ik, ik+1) for each k, the triangles
 * the fan drew. *count becomes theirs; NULL when memory runs out. */
static uint32_t *graphics_Mesh_fanTriangles(const unsigned int *fan, int fanCount, int *count) {
    enum { TRIANGLE = 3 };
    int triangles = fanCount > 2 ? fanCount - 2 : 0;
    *count = triangles * TRIANGLE;
    uint32_t *out = malloc((size_t)(*count > 0 ? *count : 1) * sizeof(*out));
    for (int k = 0; out && k < triangles; k++) {
        out[TRIANGLE * k] = fan[0];
        out[TRIANGLE * k + 1] = fan[k + 1];
        out[TRIANGLE * k + 2] = fan[k + 2];
    }
    return out;
}

void graphics_Mesh_setIndices(graphics_Mesh *mesh, unsigned int *indices, int indexCount) {
    int drawn = indexCount > 0 ? indexCount : 0;
    uint32_t *triangles = NULL;
    const void *upload = indices;
    if (mesh->drawMode == graphics_MeshDrawMode_fan && drawn > 0) {
        triangles = graphics_Mesh_fanTriangles(indices, drawn, &drawn);
        upload = triangles;
    }
    size_t bytes = drawn > 0 && upload ? (size_t)drawn * sizeof(uint32_t) : 0;
    bool ok = graphics_Mesh_upload(mesh, &mesh->indices, CLOVE_GFX_BUFFER_INDEX, upload, bytes,
                                   &mesh->indexBytes);
    free(triangles);
    mesh->indexCount = ok && indexCount > 0 ? indexCount : 0;
    mesh->drawCount = ok && bytes > 0 ? (uint32_t)drawn : 0;
    mesh->maxIndex = 0;
    for (int i = 0; i < indexCount; i++) {
        if (indices[i] > mesh->maxIndex)
            mesh->maxIndex = indices[i];
    }
}

/* By graphics_MeshDrawMode; a fan's indices are triangles already. */
static const clove_gfx_primitive MESH_PRIMITIVES[] = {CLOVE_GFX_TRIANGLES, CLOVE_GFX_TRIANGLE_STRIP,
                                                      CLOVE_GFX_TRIANGLES, CLOVE_GFX_POINTS};

/* A textureless mesh draws with the plain colour shader unless a script's
 * shader is set; with one, it samples the backend's white (docs 5.14). */
void graphics_Mesh_draw(graphics_Mesh *mesh, float x, float y, float r, float sx, float sy,
                        float ox, float oy, float kx, float ky) {
    if (mesh->indexCount == 0 || mesh->drawCount == 0 ||
        mesh->maxIndex >= (unsigned int)mesh->vertexCount || !mesh->vertices || !mesh->indices ||
        (unsigned)mesh->drawMode >= sizeof(MESH_PRIMITIVES) / sizeof(MESH_PRIMITIVES[0]))
        return;

    graphics_Shader *shader = graphics_getShader();
    if (!mesh->image && !graphics_Shader_hasCustomShader(shader)) {
        graphics_setShader(graphics_geometry_colorShader());
    }

    static const graphics_Quad quad = {0.0f, 0.0f, 1.0f, 1.0f};
    mat4x4 transform;
    m4x4_newTransform2d(&transform, x, y, r, sx, sy, ox, oy, kx, ky);
    const graphics_Draw draw = {
        .primitive = MESH_PRIMITIVES[mesh->drawMode],
        .vertices = mesh->vertices,
        .indices = mesh->indices,
        .indexType = CLOVE_GFX_INDEX_U32,
        .count = mesh->drawCount,
        .texture = mesh->image ? mesh->image->texture : NULL,
        .quad = &quad,
        .model = &transform,
        .color = graphics_getColor(),
        .ws = 1.0f,
        .hs = 1.0f,
        .lineWidth = 1.0f,
    };
    graphics_draw(&draw);
    if (shader != graphics_getShader())
        graphics_setShader(shader);
}
