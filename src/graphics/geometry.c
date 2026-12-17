/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include <stdlib.h>
#include <limits.h>
#include <string.h>
#include <math.h>

#include "../include/vector.h"
#include "../include/geometry.h"
#include "../include/graphics.h"
#include "../include/shader.h"
#include "../include/matrixstack.h"
#include "../include/vertex.h"
#include "../include/triangulate.h"

static struct {
    GLuint vao;
    GLuint dataVBO;
    GLuint dataIBO;
    size_t vertexCapacity;
    size_t indexCapacity;
    graphics_Vertex *data;
    uint32_t *index;
    graphics_Shader plainColorShader;
    float lineWidth;
    graphics_Quad quad;
    mat4x4 tr;
} moduleData;

graphics_Shader *graphics_geometry_colorShader(void) {
    return &moduleData.plainColorShader;
}

void graphics_geometry_init(void) {
    if (moduleData.vao)
        return;

    // Core profile requires a VAO for vertex attribute state.
    glGenVertexArrays(1, &moduleData.vao);
    glBindVertexArray(moduleData.vao);

    glGenBuffers(1, &moduleData.dataVBO);
    glBindBuffer(GL_ARRAY_BUFFER, moduleData.dataVBO);

    glGenBuffers(1, &moduleData.dataIBO);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, moduleData.dataIBO);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(GLfloat), 0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(GLfloat), (void *) (2 * sizeof(GLfloat)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(GLfloat), (void *) (4 * sizeof(GLfloat)));

    // Done configuring VAO state
    glBindVertexArray(0);

    graphics_Shader_new(&moduleData.plainColorShader, NULL,
                        "vec4 effect(vec4 color, Image texture, vec2 texture_coords, vec2 screen_cords ) {\n"
                        "  return color;\n"
                        "}\n");

    moduleData.lineWidth = 1.0f;
    moduleData.quad = (graphics_Quad){0.0f, 0.0f, 1.0f, 1.0f};

}

void graphics_geometry_free() {
    glDeleteVertexArrays(1, &moduleData.vao);
    glDeleteBuffers(1, &moduleData.dataIBO);
    glDeleteBuffers(1, &moduleData.dataVBO);
    free(moduleData.data);
    free(moduleData.index);
    graphics_Shader_free(&moduleData.plainColorShader);
    memset(&moduleData, 0, sizeof(moduleData));
}

static bool growBuffers(size_t vertices, size_t indices) {
    if (vertices > PTRDIFF_MAX / sizeof(*moduleData.data) ||
        indices > PTRDIFF_MAX / sizeof(*moduleData.index))
        return false;
    if (moduleData.vertexCapacity < vertices) {
        graphics_Vertex *data = realloc(moduleData.data, vertices * sizeof(*data));
        if (!data)
            return false;
        moduleData.data = data;
        moduleData.vertexCapacity = vertices;
    }
    if (moduleData.indexCapacity < indices) {
        uint32_t *index = realloc(moduleData.index, indices * sizeof(*index));
        if (!index)
            return false;
        moduleData.index = index;
        moduleData.indexCapacity = indices;
    }
    return true;
}

static graphics_Vertex point(float x, float y) {
    return (graphics_Vertex){.pos = {.x = x, .y = y}, .color = {.x = 1, .y = 1, .z = 1, .w = 1}};
}

static void drawBuffer(uint32_t indices, uint32_t vertices, GLenum type) {
    glBindVertexArray(moduleData.vao);
    glBindBuffer(GL_ARRAY_BUFFER, moduleData.dataVBO);
    glBufferData(GL_ARRAY_BUFFER, vertices * sizeof(*moduleData.data), moduleData.data, GL_STREAM_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, moduleData.dataIBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices * sizeof(*moduleData.index), moduleData.index, GL_STREAM_DRAW);

    graphics_Shader *shader = graphics_getShader();
    graphics_setShader(&moduleData.plainColorShader);
    glLineWidth(moduleData.lineWidth);
    graphics_drawArray(&moduleData.quad, &moduleData.tr, moduleData.dataIBO, indices,
                       type, GL_UNSIGNED_INT, graphics_getColor(), 1.0f, 1.0f);
    glLineWidth(1.0f);
    graphics_setShader(shader);
    glBindVertexArray(0);
}

static void drawCircle(bool filled, float x, float y, float radius, uint32_t segments,
                       float r, float sx, float sy, float ox, float oy) {
    if (segments < 3 || segments > INT_MAX - 2)
        return;
    uint32_t first = filled ? 1 : 0;
    uint32_t vertices = segments + first;
    uint32_t indices = filled ? vertices + 1 : vertices;
    if (!growBuffers(vertices, indices))
        return;
    if (filled) {
        moduleData.data[0] = point(0, 0);
        moduleData.index[0] = 0;
        moduleData.index[vertices] = first;
    }
    float step = (float)LOVE_PI2 / segments;
    for (uint32_t i = 0; i < segments; ++i) {
        float angle = -step * i;
        moduleData.data[first + i] = point(sinf(angle) * radius, cosf(angle) * radius);
        moduleData.index[first + i] = first + i;
    }
    m4x4_newTransform2d(&moduleData.tr, x, y, r, sx, sy, ox, oy, 0, 0);
    drawBuffer(indices, vertices, filled ? GL_TRIANGLE_FAN : GL_LINE_LOOP);
}

void graphics_geometry_lineCircle(float x, float y, float radius, uint32_t segments,
                                  float r, float sx, float sy, float ox, float oy) {
    drawCircle(false, x, y, radius, segments, r, sx, sy, ox, oy);
}

void graphics_geometry_fillCircle(float x, float y, float radius, uint32_t segments,
                                  float r, float sx, float sy, float ox, float oy) {
    drawCircle(true, x, y, radius, segments, r, sx, sy, ox, oy);
}

void graphics_geometry_rectangle(bool filled, float x, float y, float w, float h,
                                 float rotation, float sx, float sy, float ox, float oy) {
    enum { CORNERS = 4 };
    if (!growBuffers(CORNERS, CORNERS))
        return;
    moduleData.data[0] = point(0, 0);
    moduleData.data[1] = point(w, 0);
    moduleData.data[2] = point(w, h);
    moduleData.data[3] = point(0, h);
    for (uint32_t i = 0; i < CORNERS; i++)
        moduleData.index[i] = i;

    m4x4_newTransform2d(&moduleData.tr, x, y, rotation, sx, sy, ox, oy, 0, 0);
    drawBuffer(CORNERS, CORNERS, filled ? GL_TRIANGLE_FAN : GL_LINE_LOOP);
}

void graphics_geometry_points(float *points, uint32_t count) {
    if (!count || !growBuffers(count, count))
        return;
    for (uint32_t i = 0; i < count; i++) {
        moduleData.data[i] = point(points[2 * i], points[2 * i + 1]);
        moduleData.index[i] = i;
    }
    m4x4_newIdentity(&moduleData.tr);
    drawBuffer(count, count, GL_POINTS);
}

void graphics_geometry_line(float *points, uint32_t count) {
    graphics_geometry_polygon(false, points, count);
}

void graphics_geometry_polygon(bool filled, float *vertices, uint32_t count) {
    if (count < 2) {
        return;
    }

    /* A filled polygon has to be triangulated. This used to hand the raw
     * vertex list to GL_TRIANGLE_STRIP, which is only ever right for a
     * triangle or a strip-ordered quad: a hexagon came out with a bite taken
     * from it, and a twelve-sided polygon came out hollow -- a ring. LOVE
     * triangulates here, and so does this now. */
    uint32_t indexCount = count;
    GLenum mode = GL_LINE_STRIP;

    if (filled) {
        int wanted = math_triangulateIndexCount((int) count);
        if (wanted <= 0) {
            return;
        }
        indexCount = (uint32_t) wanted;
        mode = GL_TRIANGLES;
    }

    if (!growBuffers(count, indexCount))
        return;
    for (uint32_t i = 0; i < count; i++)
        moduleData.data[i] = point(vertices[2 * i], vertices[2 * i + 1]);

    if (filled) {
        int written = math_triangulate(vertices, (int) count, moduleData.index);
        if (written <= 0) {
            /* Self-intersecting, so there is no correct answer. A fan is what
             * it would have been anyway, and drawing something beats drawing
             * nothing while the caller works out that their outline crosses. */
            uint32_t at = 0;
            for (uint32_t i = 1; i + 1 < count; i++) {
                moduleData.index[at++] = 0;
                moduleData.index[at++] = i;
                moduleData.index[at++] = i + 1;
            }
            written = (int) at;
        }
        indexCount = (uint32_t) written;
    } else {
        for (uint32_t i = 0; i < count; i++) {
            moduleData.index[i] = i;
        }
    }

    m4x4_newIdentity(&moduleData.tr);
    drawBuffer(indexCount, count, mode);
}


void graphics_geometry_setLineWidth(float width) {
    moduleData.lineWidth = width;
}

float graphics_geometry_getLineWidth() {
    return moduleData.lineWidth;
}
