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
#include "backend/backend.h"
#include "backend/gl/gl_bridge.h" /* bridge: until 0c step 8 (the buffers' GL names) */

/* `bytes` from `data` into *buffer: written over the old contents (fresh
 * storage, DISCARD) when it is the same size, else a new buffer in its
 * place, as master's glBufferData(GL_DYNAMIC_DRAW) re-specified it; *name
 * and *had follow. No bytes, no buffer (Metal refuses an empty one). An
 * index buffer is bound with the backend's vertex array, as master bound the
 * default one for it. False, with no buffer left, when one could not be
 * made: the mesh then draws nothing rather than read past a smaller one. */
static bool graphics_Mesh_upload(graphics_Mesh *mesh, struct clove_gfx_buffer **buffer,
                                 GLuint *name, clove_gfx_buffer_kind kind, const void *data,
                                 size_t bytes, size_t *had) {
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
    *name = clove_gfx_gl_buffer_name(made); /* bridge: until 0c step 8 */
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
    mesh->vbo = mesh->ibo = 0;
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
    mesh->ibo = mesh->vbo = 0;
}

void graphics_Mesh_setTexture(graphics_Mesh *mesh, graphics_Image *image) {
    mesh->image = image;
}

void graphics_Mesh_setVertices(graphics_Mesh *mesh, graphics_Vertex *vertices, int vertexCount) {
    size_t bytes = vertexCount > 0 ? (size_t)vertexCount * sizeof(*vertices) : 0;
    bool ok = graphics_Mesh_upload(mesh, &mesh->vertices, &mesh->vbo, CLOVE_GFX_BUFFER_VERTEX,
                                   vertices, bytes, &mesh->vertexBytes);
    mesh->vertexCount = ok && vertexCount > 0 ? vertexCount : 0;
}

void graphics_Mesh_setIndices(graphics_Mesh *mesh, unsigned int *indices, int indexCount) {
    size_t bytes = indexCount > 0 ? (size_t)indexCount * sizeof(*indices) : 0;
    bool ok = graphics_Mesh_upload(mesh, &mesh->indices, &mesh->ibo, CLOVE_GFX_BUFFER_INDEX,
                                   indices, bytes, &mesh->indexBytes);
    mesh->indexCount = ok && indexCount > 0 ? indexCount : 0;
    mesh->maxIndex = 0;
    for (int i = 0; i < indexCount; i++) {
        if (indices[i] > mesh->maxIndex)
            mesh->maxIndex = indices[i];
    }
}

void graphics_Mesh_draw(graphics_Mesh *mesh, float x, float y, float r, float sx, float sy,
                        float ox, float oy, float kx, float ky) {
    if (mesh->indexCount == 0 || mesh->maxIndex >= (unsigned int)mesh->vertexCount ||
        !mesh->vertices || !mesh->indices)
        return;

    graphics_Shader *shader = graphics_getShader();
    if (mesh->image) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, mesh->image->texID);
    } else if (!graphics_Shader_hasCustomShader(shader)) {
        graphics_setShader(graphics_geometry_colorShader());
    }

    static const graphics_Quad quad = {0.0f, 0.0f, 1.0f, 1.0f};
    mat4x4 transform;
    m4x4_newTransform2d(&transform, x, y, r, sx, sy, ox, oy, kx, ky);
    graphics_bindDefaultVao();
    glBindBuffer(GL_ARRAY_BUFFER, mesh->vbo);
    graphics_drawArray(&quad, &transform, mesh->ibo, mesh->indexCount, mesh->drawMode,
                       GL_UNSIGNED_INT, graphics_getColor(), 1.0f, 1.0f);
    if (shader != graphics_getShader())
        graphics_setShader(shader);
}
