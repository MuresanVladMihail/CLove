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
    float glLineWidthMax; /* the widest glLineWidth() takes: findLineWidthLimit() */
    graphics_Quad quad;
    mat4x4 tr;
} moduleData;

graphics_Shader *graphics_geometry_colorShader(void) {
    return &moduleData.plainColorShader;
}

/* A forward-compatible core context -- every desktop one: graphics.c asks for
 * it -- refuses any line width above 1 with GL_INVALID_VALUE, and the line is
 * drawn 1 pixel wide. macOS reports the range as 1..1; Mesa reports more and
 * refuses all the same, so the context's flags decide. ES clamps a width to
 * GL_ALIASED_LINE_WIDTH_RANGE by itself (and draws wide lines as triangles
 * here, buildWideLine()). */
static void findLineWidthLimit(void) {
    GLfloat range[2] = {1.0f, 1.0f};
    glGetFloatv(GL_ALIASED_LINE_WIDTH_RANGE, range);
    moduleData.glLineWidthMax = range[1] > 1.0f ? range[1] : 1.0f;
#ifndef CLOVE_ES
    GLint flags = 0;
    glGetIntegerv(GL_CONTEXT_FLAGS, &flags);
    if (flags & GL_CONTEXT_FLAG_FORWARD_COMPATIBLE_BIT) {
        moduleData.glLineWidthMax = 1.0f;
    }
#endif
}

/* What glLineWidth() is given for the script's width (positive: the binding
 * checks): no wider than the context takes. That is the width GL drew with
 * after refusing a wider one, without the GL error the refusal left behind
 * on every frame (CLOVE_GL_DEBUG reports it). */
static float glLineWidthFor(float width) {
    return width < moduleData.glLineWidthMax ? width : moduleData.glLineWidthMax;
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
    findLineWidthLimit();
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

#ifdef CLOVE_ES
/* OpenGL ES only has to rasterize lines 1 pixel wide, and where it does more
 * (the iOS Simulator reports GL_ALIASED_LINE_WIDTH_RANGE 1..64) it draws
 * each segment of a wide line as its own parallelogram: notches at every
 * corner and gaps round a circle. So on ES a line wider than 1 is drawn as
 * triangles, the same on every GPU. (Desktop core profiles accept no width
 * but 1 at all; that path is left as it is.)
 *
 * Widens the first `vertices` points of moduleData.data, in order, closed
 * when `loop`. It keeps glLineWidth's meaning -- the width is in framebuffer
 * pixels, whatever the transform -- by taking the points to window space
 * (view * model) on the CPU, widening them there with mitred joins (limited
 * to 4x the half width, so a hairpin turn does not shoot off), and drawing
 * with the identity as view and model. Leaves the triangles in
 * moduleData.data/index and returns the index count, or 0 when there is
 * nothing to draw. */
static uint32_t buildWideLine(uint32_t vertices, bool loop) {
    if (vertices < 2)
        return 0;
    const uint32_t segments = loop ? vertices : vertices - 1;
    const float half = moduleData.lineWidth * 0.5f;

    /* points in window space, then the unit direction of each segment */
    float *p = malloc(sizeof(float) * 2 * (size_t)vertices);
    float *d = malloc(sizeof(float) * 2 * (size_t)segments);
    if (!p || !d) {
        free(p);
        free(d);
        return 0;
    }
    mat4x4 m;
    m4x4_mulM4x4(&m, matrixstack_head(), &moduleData.tr);
    for (uint32_t i = 0; i < vertices; i++) {
        float x = moduleData.data[i].pos.x;
        float y = moduleData.data[i].pos.y;
        p[2 * i] = m.m[0][0] * x + m.m[1][0] * y + m.m[2][0] * 0.1f + m.m[3][0];
        p[2 * i + 1] = m.m[0][1] * x + m.m[1][1] * y + m.m[2][1] * 0.1f + m.m[3][1];
    }
    bool any = false;
    for (uint32_t k = 0; k < segments; k++) {
        uint32_t b = (k + 1) % vertices;
        float dx = p[2 * b] - p[2 * k];
        float dy = p[2 * b + 1] - p[2 * k + 1];
        float len = sqrtf(dx * dx + dy * dy);
        if (len > 1e-6f) {
            d[2 * k] = dx / len;
            d[2 * k + 1] = dy / len;
            any = true;
        } else {
            d[2 * k] = d[2 * k + 1] = 0.0f; /* filled in below */
        }
    }
    if (!any) {
        free(p);
        free(d);
        return 0;
    }
    /* a zero-length segment takes the direction of the one before it (or,
     * at the start, of the first real one) */
    for (uint32_t pass = 0; pass < 2; pass++) {
        for (uint32_t k = 0; k < segments; k++) {
            if (d[2 * k] == 0.0f && d[2 * k + 1] == 0.0f) {
                uint32_t prev = k > 0 ? k - 1 : segments - 1;
                d[2 * k] = d[2 * prev];
                d[2 * k + 1] = d[2 * prev + 1];
            }
        }
    }

    if (!growBuffers(2 * (size_t)vertices, 6 * (size_t)segments)) {
        free(p);
        free(d);
        return 0;
    }
    for (uint32_t i = 0; i < vertices; i++) {
        /* the normals of the segments into and out of this point */
        uint32_t in = (i > 0) ? i - 1 : (loop ? segments - 1 : 0);
        uint32_t out = (i < segments) ? i : segments - 1;
        float nix = -d[2 * in + 1], niy = d[2 * in];
        float nox = -d[2 * out + 1], noy = d[2 * out];
        float mx = nix + nox, my = niy + noy;
        float mlen = sqrtf(mx * mx + my * my);
        float ox, oy;
        if (mlen < 1e-3f) {
            /* the line doubles back on itself: no mitre to speak of */
            ox = nox * half;
            oy = noy * half;
        } else {
            mx /= mlen;
            my /= mlen;
            float c = mx * nox + my * noy; /* cos of half the turn */
            float scale = half / (c > 0.25f ? c : 0.25f);
            ox = mx * scale;
            oy = my * scale;
        }
        moduleData.data[2 * i] = point(p[2 * i] + ox, p[2 * i + 1] + oy);
        moduleData.data[2 * i + 1] = point(p[2 * i] - ox, p[2 * i + 1] - oy);
    }
    uint32_t at = 0;
    for (uint32_t k = 0; k < segments; k++) {
        uint32_t a = 2 * k;
        uint32_t b = 2 * ((k + 1) % vertices);
        moduleData.index[at++] = a;
        moduleData.index[at++] = a + 1;
        moduleData.index[at++] = b;
        moduleData.index[at++] = a + 1;
        moduleData.index[at++] = b + 1;
        moduleData.index[at++] = b;
    }
    free(p);
    free(d);
    return at;
}
#endif

static void uploadAndDraw(uint32_t indices, uint32_t vertices, GLenum type) {
    glBindVertexArray(moduleData.vao);
    glBindBuffer(GL_ARRAY_BUFFER, moduleData.dataVBO);
    glBufferData(GL_ARRAY_BUFFER, vertices * sizeof(*moduleData.data), moduleData.data, GL_STREAM_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, moduleData.dataIBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices * sizeof(*moduleData.index), moduleData.index, GL_STREAM_DRAW);

    graphics_Shader *shader = graphics_getShader();
    graphics_setShader(&moduleData.plainColorShader);
    glLineWidth(glLineWidthFor(moduleData.lineWidth));
    graphics_drawArray(&moduleData.quad, &moduleData.tr, moduleData.dataIBO, indices,
                       type, GL_UNSIGNED_INT, graphics_getColor(), 1.0f, 1.0f);
    glLineWidth(1.0f);
    graphics_setShader(shader);
    glBindVertexArray(0);
}

static void drawBuffer(uint32_t indices, uint32_t vertices, GLenum type) {
#ifdef CLOVE_ES
    /* Every outline here is drawn with identity indices, so the points are
     * moduleData.data in order. */
    if ((type == GL_LINE_STRIP || type == GL_LINE_LOOP) && moduleData.lineWidth > 1.0f) {
        uint32_t count = buildWideLine(vertices, type == GL_LINE_LOOP);
        if (count == 0)
            return;
        mat4x4 view = *matrixstack_head();
        m4x4_newIdentity(matrixstack_head());
        m4x4_newIdentity(&moduleData.tr);
        uploadAndDraw(count, 2 * vertices, GL_TRIANGLES);
        *matrixstack_head() = view;
        return;
    }
#endif
    uploadAndDraw(indices, vertices, type);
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
