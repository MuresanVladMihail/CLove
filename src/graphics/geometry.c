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
    bool initialized;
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

/* The shapes' vertices and indices go into the backend's stream memory at
 * each draw (docs 5.6): nothing of the GPU's is made here but the shader. */
void graphics_geometry_init(void) {
    if (moduleData.initialized)
        return;
    moduleData.initialized = true;

    graphics_Shader_new(&moduleData.plainColorShader, NULL,
                        "vec4 effect(vec4 color, Image texture, vec2 texture_coords, vec2 screen_cords ) {\n"
                        "  return color;\n"
                        "}\n");

    moduleData.lineWidth = 1.0f;
    moduleData.quad = (graphics_Quad){0.0f, 0.0f, 1.0f, 1.0f};

}

void graphics_geometry_free() {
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

/* How a shape's points are joined; the backend draws no fans and no loops. */
typedef enum { SHAPE_POINTS, SHAPE_STRIP, SHAPE_LOOP, SHAPE_TRIANGLES, SHAPE_FAN } shape_kind;

/* The first `count` indices of moduleData.index, a fan, as the triangles it
 * draws: (i0, ik, ik+1). Returns how many indices that is; 0 for a fan of
 * fewer than three or when memory runs out. */
static uint32_t fanToTriangles(uint32_t count) {
    enum { TRIANGLE = 3 };
    if (count < TRIANGLE) {
        return 0;
    }
    uint32_t triangles = count - 2;
    uint32_t *fan = malloc(count * sizeof(*fan));
    if (!fan || !growBuffers(moduleData.vertexCapacity, (size_t)TRIANGLE * triangles)) {
        free(fan);
        return 0;
    }
    memcpy(fan, moduleData.index, count * sizeof(*fan));
    for (uint32_t k = 0; k < triangles; k++) {
        moduleData.index[TRIANGLE * k] = fan[0];
        moduleData.index[TRIANGLE * k + 1] = fan[k + 1];
        moduleData.index[TRIANGLE * k + 2] = fan[k + 2];
    }
    free(fan);
    return TRIANGLE * triangles;
}

/* The first `count` indices of moduleData.index, a loop, as the strip that
 * draws it: the first index again at the end. 0 when memory runs out. */
static uint32_t loopToStrip(uint32_t count) {
    if (count == 0 || !growBuffers(moduleData.vertexCapacity, (size_t)count + 1)) {
        return 0;
    }
    moduleData.index[count] = moduleData.index[0];
    return count + 1;
}

/* The shape in moduleData.data and .index, in the backend's stream memory,
 * drawn with the plain colour shader (master's per-shape glBufferData of
 * both, GL_STREAM_DRAW, then glDrawElements). */
/* `bytes` of `data` into this frame's stream memory: its buffer, and the
 * offset in *offset; NULL when there is no room. */
static clove_gfx_buffer *streamCopy(clove_gfx_buffer_kind kind, const void *data, size_t bytes,
                                    size_t *offset) {
    clove_gfx_buffer *buffer = NULL;
    void *to = clove_gfx->stream_alloc(kind, bytes, &buffer, offset);
    if (!to) {
        return NULL;
    }
    memcpy(to, data, bytes);
    return buffer;
}

static void uploadAndDraw(uint32_t indices, uint32_t vertices, clove_gfx_primitive primitive) {
    if (!clove_gfx || indices == 0 || vertices == 0) {
        return;
    }
    size_t vertexOffset = 0;
    size_t indexOffset = 0;
    clove_gfx_buffer *vertexBuffer = streamCopy(CLOVE_GFX_BUFFER_VERTEX, moduleData.data,
                                                vertices * sizeof(*moduleData.data), &vertexOffset);
    clove_gfx_buffer *indexBuffer =
        vertexBuffer ? streamCopy(CLOVE_GFX_BUFFER_INDEX, moduleData.index,
                                  indices * sizeof(*moduleData.index), &indexOffset)
                     : NULL;
    if (!vertexBuffer || !indexBuffer) {
        return;
    }

    graphics_Shader *shader = graphics_getShader();
    graphics_setShader(&moduleData.plainColorShader);
    const graphics_Draw draw = {
        .primitive = primitive,
        .vertices = vertexBuffer,
        .vertexOffset = vertexOffset,
        .indices = indexBuffer,
        .indexOffset = indexOffset,
        .indexType = CLOVE_GFX_INDEX_U32,
        .count = indices,
        .texture = NULL,
        .quad = &moduleData.quad,
        .model = &moduleData.tr,
        .color = graphics_getColor(),
        .ws = 1.0f,
        .hs = 1.0f,
        .lineWidth = moduleData.lineWidth,
    };
    graphics_draw(&draw);
    graphics_setShader(shader);
}

/* Where the GPU draws no wide lines (CAP_WIDE_LINES_AS_TRIANGLES: OpenGL ES),
 * a line wider than 1 is triangles, built in window space and drawn with
 * the identity as view and model. */
static bool wideLinesAsTriangles(void) {
    if (!clove_gfx) {
        return false;
    }
    clove_gfx_caps caps;
    clove_gfx->caps(&caps);
    return (caps.flags & CLOVE_GFX_CAP_WIDE_LINES_AS_TRIANGLES) != 0;
}

static void drawBuffer(uint32_t indices, uint32_t vertices, shape_kind kind) {
    /* Every outline here is drawn with identity indices, so the points are
     * moduleData.data in order. */
    if ((kind == SHAPE_STRIP || kind == SHAPE_LOOP) && moduleData.lineWidth > 1.0f &&
        wideLinesAsTriangles()) {
        uint32_t count = buildWideLine(vertices, kind == SHAPE_LOOP);
        if (count == 0)
            return;
        mat4x4 view = *matrixstack_head();
        m4x4_newIdentity(matrixstack_head());
        m4x4_newIdentity(&moduleData.tr);
        uploadAndDraw(count, 2 * vertices, CLOVE_GFX_TRIANGLES);
        *matrixstack_head() = view;
        return;
    }
    switch (kind) {
    case SHAPE_FAN:
        uploadAndDraw(fanToTriangles(indices), vertices, CLOVE_GFX_TRIANGLES);
        break;
    case SHAPE_LOOP:
        uploadAndDraw(loopToStrip(indices), vertices, CLOVE_GFX_LINE_STRIP);
        break;
    case SHAPE_STRIP:
        uploadAndDraw(indices, vertices, CLOVE_GFX_LINE_STRIP);
        break;
    case SHAPE_TRIANGLES:
        uploadAndDraw(indices, vertices, CLOVE_GFX_TRIANGLES);
        break;
    default:
        uploadAndDraw(indices, vertices, CLOVE_GFX_POINTS);
        break;
    }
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
    drawBuffer(indices, vertices, filled ? SHAPE_FAN : SHAPE_LOOP);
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
    drawBuffer(CORNERS, CORNERS, filled ? SHAPE_FAN : SHAPE_LOOP);
}

void graphics_geometry_points(float *points, uint32_t count) {
    if (!count || !growBuffers(count, count))
        return;
    for (uint32_t i = 0; i < count; i++) {
        moduleData.data[i] = point(points[2 * i], points[2 * i + 1]);
        moduleData.index[i] = i;
    }
    m4x4_newIdentity(&moduleData.tr);
    drawBuffer(count, count, SHAPE_POINTS);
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
    shape_kind mode = SHAPE_STRIP;

    if (filled) {
        int wanted = math_triangulateIndexCount((int) count);
        if (wanted <= 0) {
            return;
        }
        indexCount = (uint32_t) wanted;
        mode = SHAPE_TRIANGLES;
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
