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

void graphics_Mesh_new(graphics_Mesh *mesh, int vertexCount, graphics_Vertex *vertices,
                       int indexCount, unsigned int *indices, graphics_MeshDrawMode drawMode) {
    mesh->image = NULL;
    mesh->drawMode = drawMode;
    glGenBuffers(1, &mesh->vbo);
    glGenBuffers(1, &mesh->ibo);
    graphics_Mesh_setVertices(mesh, vertices, vertexCount);
    graphics_Mesh_setIndices(mesh, indices, indexCount);
}

void graphics_Mesh_free(graphics_Mesh *mesh) {
    glDeleteBuffers(1, &mesh->ibo);
    glDeleteBuffers(1, &mesh->vbo);
}

void graphics_Mesh_setTexture(graphics_Mesh *mesh, graphics_Image *image) {
    mesh->image = image;
}

void graphics_Mesh_setVertices(graphics_Mesh *mesh, graphics_Vertex *vertices, int vertexCount) {
    glBindBuffer(GL_ARRAY_BUFFER, mesh->vbo);
    glBufferData(GL_ARRAY_BUFFER, vertexCount * sizeof(*vertices), vertices, GL_DYNAMIC_DRAW);
    mesh->vertexCount = vertexCount;
}

void graphics_Mesh_setIndices(graphics_Mesh *mesh, unsigned int *indices, int indexCount) {
    // The element buffer binding belongs to the VAO, including during uploads.
    graphics_bindDefaultVao();
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh->ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indexCount * sizeof(*indices), indices, GL_DYNAMIC_DRAW);
    mesh->indexCount = indexCount;
    mesh->maxIndex = 0;
    for (int i = 0; i < indexCount; i++) {
        if (indices[i] > mesh->maxIndex)
            mesh->maxIndex = indices[i];
    }
}

void graphics_Mesh_draw(graphics_Mesh *mesh, float x, float y, float r, float sx, float sy,
                        float ox, float oy, float kx, float ky) {
    if (mesh->indexCount == 0 || mesh->maxIndex >= (unsigned int)mesh->vertexCount)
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
