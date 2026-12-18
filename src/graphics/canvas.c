#include "../include/canvas.h"
#include "../include/graphics.h"
#include "../include/vertex.h"
#include "backend/backend.h"
#include "backend/gl/gl_bridge.h" /* bridge: until 0c (the colour texture's GL name) */

#include <stddef.h>
#include <stdlib.h>

static graphics_Vertex const imageData[] = {{{0.0f, 0.0f}, {0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}},
                                            {{1.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}},
                                            {{0.0f, 1.0f}, {0.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}},
                                            {{1.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}}};

static unsigned char const imageIndices[] = {0, 1, 2, 3};

// This is the actual quad onto which we draw our texture. It gets a vertex
// array of its own, like every graphics_Image: without one the attribute
// setup below landed on whichever VAO happened to be bound (an error in a
// core profile when none was), and drawing a canvas only worked because
// graphics_drawArray() fell back to the default VAO when it found none.
static void setup_quad(graphics_Canvas *c) {
    glGenVertexArrays(1, &c->image.vao);
    glBindVertexArray(c->image.vao);

    glGenBuffers(1, &c->image.vbo);
    glGenBuffers(1, &c->image.ibo);

    glBindBuffer(GL_ARRAY_BUFFER, c->image.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(imageData), imageData, GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, c->image.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(imageIndices), imageIndices, GL_STATIC_DRAW);

    /* The shaders' vPos, vUV and vColor (layout locations 0, 1, 2). */
    const GLsizei stride = sizeof(graphics_Vertex);
    const GLint vec2Size = sizeof(vec2) / sizeof(float);
    const GLint vec4Size = sizeof(vec4) / sizeof(float);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, vec2Size, GL_FLOAT, GL_FALSE, stride, 0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, vec2Size, GL_FLOAT, GL_FALSE, stride,
                          (GLvoid const *)offsetof(graphics_Vertex, uv));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, vec4Size, GL_FLOAT, GL_FALSE, stride,
                          (GLvoid const *)offsetof(graphics_Vertex, color));

    glBindVertexArray(0);
}

/* The quad's vertex array and buffers; the colour texture and the target
 * are the backend's. */
static void free_quad(graphics_Canvas *c) {
    glDeleteBuffers(1, &c->image.ibo);
    glDeleteBuffers(1, &c->image.vbo);
    glDeleteVertexArrays(1, &c->image.vao);
    c->image.ibo = c->image.vbo = c->image.vao = 0;
}

/* The colour texture: RGBA8, zeros (transparent black), linear filters, as
 * master's glTexImage2D(NULL) gave it; then the target, and the screen bound
 * after with no viewport, as master's graphics_Canvas_new() left it
 * (docs 5.14). */
bool graphics_Canvas_new(graphics_Canvas *c, int width, int height) {
    if (!clove_gfx) {
        return false;
    }
    setup_quad(c);
    c->gfx = clove_gfx;
    const clove_gfx_texture_desc desc = {width, height, CLOVE_GFX_FORMAT_RGBA8, false, true, NULL};
    c->color = clove_gfx->texture_new(&desc);
    c->target = c->color ? clove_gfx->target_new(c->color, false) : NULL;
    graphics_bindScreen();
    graphics_checkGLError("graphics_Canvas_new");
    if (!c->target) { /* the backend said why; the caller reports it */
        clove_gfx->texture_free(c->color);
        c->color = NULL;
        c->gfx = NULL;
        free_quad(c);
        return false;
    }

    c->image.texID = clove_gfx_gl_texture_name(c->color); /* bridge: until 0c step 8 */
    /* The canvas owns the texture (gfx stays NULL: graphics_Image_free()
     * does not free it). It reads back as texture_new() made it: linear,
     * and repeating, GL's own wrap, which no setFilter() ever clamped. */
    c->image.texture = c->color;
    c->image.gfx = NULL;
    c->image.format = (int) CLOVE_GFX_FORMAT_RGBA8;
    c->image.filter = graphics_Texture_newFilter;
    c->image.wrap = (graphics_Wrap){graphics_WrapMode_repeat, graphics_WrapMode_repeat};
    c->image.width = width;
    c->image.height = height;
    c->image.texWidth = width;
    c->image.texHeight = height;
    /* A canvas is always plain pixels; graphics_Image_draw() and
     * graphics_Image_free() both look at these. */
    c->image.svg = NULL;
    c->image.vectorScale = 1.0f;
    c->image.vectorPinScale = 0.0f;
    return true;
}

/* The target before its texture; the bound canvas leaves the screen bound
 * (backend.h target_free). Freed after the graphics shut down (by a script's
 * garbage collector that runs last), there is no GL for the quad, and the
 * backend that made it frees its handles without GL (backend.h shutdown). */
void graphics_Canvas_free(graphics_Canvas *canvas) {
    const clove_gfx_backend *gfx = canvas->gfx;
    if (!gfx) {
        return;
    }
    if (clove_gfx) {
        free_quad(canvas);
        graphics_releaseTarget(canvas->target);
    }
    gfx->target_free(canvas->target);
    gfx->texture_free(canvas->color);
    canvas->gfx = NULL;
    canvas->target = NULL;
    canvas->color = NULL;
    canvas->image.texID = 0;
    canvas->image.texture = NULL;
}

void graphics_Canvas_draw(graphics_Canvas *canvas, graphics_Quad const *quad, float x, float y,
                          float r, float sx, float sy, float ox, float oy, float kx, float ky) {
    graphics_Image_draw(&canvas->image, quad, x, y, r, sx, sy, ox, oy, kx, ky);
}

void graphics_setCanvas(graphics_Canvas *canvas) {
    if (!clove_gfx) {
        return;
    }
    if (canvas != NULL) {
        int width = canvas->image.width;
        int height = canvas->image.height;
        graphics_setTarget(canvas->target);
        graphics_setViewport(0, 0, width, height);
        graphics_setProjection2d(canvas->target, width, height);
    } else {
        int width = graphics_getWidth();
        int height = graphics_getHeight();
        graphics_bindScreen();
        graphics_setViewport(0, 0, width, height);
        graphics_setProjection2d(CLOVE_GFX_SCREEN, width, height);
    }
}

int graphics_Canvas_getWidth(graphics_Canvas const *canvas) {
    return canvas ? canvas->image.width : 0;
}

int graphics_Canvas_getHeight(graphics_Canvas const *canvas) {
    return canvas ? canvas->image.height : 0;
}
