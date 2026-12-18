/*
#   clove
#
#   Copyright (C) 2017-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "shader.h"
#include "image.h"
#include "quad.h"
#include "vertex.h"
#include "graphics.h"

#include "imagedata.h"
#include "vector.h"

/* CLove's values (master's were GL's). A fan is drawn as indexed triangles
 * (0, i, i + 1): the backend has no fans (backend.h). */
typedef enum {
    graphics_MeshDrawMode_fan = 0,
    graphics_MeshDrawMode_strip = 1,
    graphics_MeshDrawMode_triangles = 2,
    graphics_MeshDrawMode_points = 3
} graphics_MeshDrawMode;

struct clove_gfx_buffer;
struct clove_gfx_backend;

typedef struct {
    /* The backend's buffers: the vertices and the indices drawn (a fan's
     * already as triangles). */
    struct clove_gfx_buffer *vertices;
    struct clove_gfx_buffer *indices;
    const struct clove_gfx_backend *gfx; /* the backend that made them */
    uint32_t drawCount;
    size_t vertexBytes; /* the sizes the buffers were made with */
    size_t indexBytes;
    graphics_Image *image;
    graphics_MeshDrawMode drawMode;
    int vertexCount;
    int indexCount;
    unsigned int maxIndex;
} graphics_Mesh;

void graphics_Mesh_new(graphics_Mesh* mesh, int vertexCount, graphics_Vertex* vertices, int indexCount, unsigned int* indices, graphics_MeshDrawMode drawMode);
void graphics_Mesh_free(graphics_Mesh* mesh);

void graphics_Mesh_setTexture(graphics_Mesh* mesh, graphics_Image* image);

void graphics_Mesh_setVertices(graphics_Mesh* mesh, graphics_Vertex* vertices, int vertexCount);
void graphics_Mesh_setIndices(graphics_Mesh* mesh, unsigned int* indices, int indexCount);

void graphics_Mesh_draw(graphics_Mesh* mesh, float x, float y, float r, float sx, float sy, float ox, float oy, float kx, float ky);
