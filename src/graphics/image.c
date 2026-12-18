/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include <limits.h>
#include <math.h>
#include <stdlib.h>

#include "../include/image.h"
#include "../include/imagedata.h"
#include "../include/graphics.h"
#include "../include/vertex.h"
#include "../include/shader.h"
#include "../include/matrixstack.h"
#include "../include/svg.h"
#include "../include/utils.h"
#include "backend/backend.h"
#include "backend/gl/gl_bridge.h" /* bridge: until 0c step 8 (the texture's GL name) */

#include <string.h>

/* Ceiling for automatic re-rasterization of vector art: a 4096x4096 RGBA
 * texture is already 64MB, and a game that really wants more can pin the scale
 * itself with graphics_Image_setVectorScale(). */
#define GRAPHICS_MAX_VECTOR_SIZE 4096

static graphics_Vertex const imageData[] = {
    {{0.0f, 0.0f}, {0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}},
    {{1.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}},
    {{0.0f, 1.0f}, {0.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}},
    {{1.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}}
};

static unsigned char const imageIndices[] = {0, 1, 2, 3};

static struct {
    struct clove_gfx_buffer *vertices;
    struct clove_gfx_buffer *indices;
    GLuint vbo; /* their GL names, bridge: until 0c step 8 */
    GLuint ibo;
    GLuint vao;
} quad;

/* The quad's buffers through the backend (the index buffer bound with its
 * vertex array, as master's images bound theirs with their own), then the
 * vertex array that reads them: graphics_drawArray() points its attributes
 * at the bound vertex buffer at every draw. */
void graphics_image_init(void) {
    graphics_image_shutdown();
    if (!clove_gfx) {
        return;
    }
    quad.vertices = clove_gfx->buffer_new(CLOVE_GFX_BUFFER_VERTEX, CLOVE_GFX_USAGE_STATIC,
                                          sizeof(imageData), imageData);
    quad.indices = clove_gfx->buffer_new(CLOVE_GFX_BUFFER_INDEX, CLOVE_GFX_USAGE_STATIC,
                                         sizeof(imageIndices), imageIndices);
    quad.vbo = clove_gfx_gl_buffer_name(quad.vertices);
    quad.ibo = clove_gfx_gl_buffer_name(quad.indices);
    glGenVertexArrays(1, &quad.vao);
    glBindVertexArray(quad.vao);
    glBindBuffer(GL_ARRAY_BUFFER, quad.vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, quad.ibo);
    glBindVertexArray(0);
}

void graphics_image_shutdown(void) {
    if (clove_gfx) {
        clove_gfx->buffer_free(quad.vertices);
        clove_gfx->buffer_free(quad.indices);
        if (quad.vao) {
            glDeleteVertexArrays(1, &quad.vao);
        }
    }
    quad.vertices = quad.indices = NULL;
    quad.vbo = quad.ibo = quad.vao = 0;
}

/* The GPU's largest texture side (caps), at most GRAPHICS_MAX_VECTOR_SIZE. */
int graphics_Image_getMaxVectorSize(void) {
    int value = 0;
    if (clove_gfx) {
        clove_gfx_caps caps;
        clove_gfx->caps(&caps);
        value = caps.max_texture_size;
    }
    if (value <= 0 || value > GRAPHICS_MAX_VECTOR_SIZE) {
        value = GRAPHICS_MAX_VECTOR_SIZE;
    }
    return value;
}

/* The backend's format for an image of `channels`: one channel is alpha
 * (sampled 1, 1, 1, a), two are luminance and alpha, anything else RGBA.
 * Three channels become RGBA with an opaque alpha (expand_rgb): the backend
 * has no RGB format, and RGB8 sampled alpha 1, as 255 does. */
static clove_gfx_format graphics_Image_format(int channels) {
    return channels == 1   ? CLOVE_GFX_FORMAT_ALPHA8
           : channels == 2 ? CLOVE_GFX_FORMAT_LUMINANCE_ALPHA8
                           : CLOVE_GFX_FORMAT_RGBA8;
}

/* Bytes in a pixel of three channels, and of four. */
enum { RGB_BYTES = 3, RGBA_BYTES = 4 };

static unsigned char *graphics_Image_expandRgb(const unsigned char *rgb, int w, int h) {
    if (!rgb || w <= 0 || h <= 0) {
        return NULL;
    }
    size_t count = (size_t)w * (size_t)h;
    unsigned char *rgba = malloc(count * RGBA_BYTES);
    if (!rgba) {
        return NULL;
    }
    for (size_t i = 0; i < count; i++) {
        memcpy(rgba + i * RGBA_BYTES, rgb + i * RGB_BYTES, RGB_BYTES);
        rgba[i * RGBA_BYTES + RGB_BYTES] = UCHAR_MAX;
    }
    return rgba;
}

/* The texture goes back to the backend that made it, which frees it without
 * GL after a shutdown (backend.h). */
static void graphics_Image_freeTexture(graphics_Image *img) {
    if (img->gfx && img->texture) {
        img->gfx->texture_free(img->texture);
    }
    img->texture = NULL;
    img->gfx = NULL;
    img->texID = 0;
    if (img->ref) {
        img->ref->texID = 0;
    }
}

graphics_TextureRef *graphics_TextureRef_retain(graphics_TextureRef *ref) {
    if (ref) {
        ref->holders++;
    }
    return ref;
}

void graphics_TextureRef_release(graphics_TextureRef *ref) {
    if (ref && --ref->holders <= 0) {
        free(ref);
    }
}

static bool texture_matches(const graphics_Image *img, int w, int h, clove_gfx_format format) {
    return img->texWidth == w && img->texHeight == h && img->format == (int)format;
}

/* A new texture in place of the image's: the new one first, so when it
 * cannot be made the image keeps the one it has. The shared name follows. */
static bool graphics_Image_replaceTexture(graphics_Image *img, int w, int h,
                                          clove_gfx_format format, const void *pixels) {
    const clove_gfx_texture_desc desc = {w, h, format, false, false, pixels};
    clove_gfx_texture *made = clove_gfx->texture_new(&desc);
    if (!made) {
        return false;
    }
    graphics_TextureRef *ref = img->ref;
    img->ref = NULL; /* freeTexture() would zero it */
    graphics_Image_freeTexture(img);
    img->ref = ref;
    img->texture = made;
    img->gfx = clove_gfx;
    img->texID = clove_gfx_gl_texture_name(made); /* bridge: until 0c step 8 */
    if (img->ref) {
        img->ref->texID = img->texID;
    }
    img->format = (int)format;
    return true;
}

/* Level 0 from `pixels`: written into the texture the image has when it is
 * of the same size and format (the texture keeps its sampler), else a new
 * texture in its place. *made is true for a new one. False, with no texture
 * left, when the backend could not make it. */
static bool graphics_Image_upload(graphics_Image *img, int w, int h, int channels,
                                  const void *pixels, bool *made) {
    *made = false;
    if (!clove_gfx) {
        return false;
    }
    unsigned char *expanded = NULL;
    if (channels == RGB_BYTES) {
        expanded = graphics_Image_expandRgb(pixels, w, h);
        if (!expanded) {
            clove_error("Error: no pixels, or out of memory, for a %dx%d image\n", w, h);
            return false;
        }
        pixels = expanded;
    }
    clove_gfx_format format = graphics_Image_format(channels);
    clove_gfx_texture *texture = img->texture;
    bool ok = true;
    if (texture && img->gfx == clove_gfx && texture_matches(img, w, h, format)) {
        clove_gfx->texture_write(texture, NULL, pixels);
    } else {
        ok = graphics_Image_replaceTexture(img, w, h, format, pixels);
        *made = ok;
    }
    free(expanded);
    return ok;
}

int graphics_Image_isVector(graphics_Image const *img) {
    return img->svg != NULL;
}

float graphics_Image_getVectorScale(graphics_Image const *img) {
    return img->svg ? img->vectorScale : 1.0f;
}

/* Rasterizes the vector art at `scale` and replaces the texture with it. The
 * texture object itself is reused, so filter, wrap and swizzle settings (which
 * live on the object, not on the level) survive untouched. */
static int graphics_Image_rasterizeVector(graphics_Image *img, float scale) {
    int w, h;
    unsigned char *pixels = svg_Document_rasterize(img->svg, scale, &w, &h);
    if (!pixels) {
        clove_error("Error: could not rasterize vector image: %s\n", svg_error());
        return 0;
    }

    bool made = false;
    bool uploaded = graphics_Image_upload(img, w, h, RGBA_BYTES, pixels, &made);
    free(pixels);
    if (!uploaded) {
        clove_error("Error: could not make a %dx%d texture for vector art\n", w, h);
        return 0; /* the texture it had stays */
    }

    /* The filter and wrap stay what the game set: master kept the texture
     * object, a new texture is told them again. A new level 0 strands a
     * mip chain built for the old one: it is built again. */
    if (made) {
        graphics_Texture_setWrap(img->texture, &img->filter, &img->wrap);
    }
    graphics_Texture_refreshMipmaps(img->texture, &img->filter);
    graphics_checkGLError("vector image upload");

    img->texWidth = w;
    img->texHeight = h;
    img->vectorScale = scale;
    return 1;
}

int graphics_Image_setVectorScale(graphics_Image *img, float scale) {
    if (!img->svg)
        return 0;

    if (scale <= 0.0f) {
        /* Back to following whatever the image is drawn at. */
        img->vectorPinScale = 0.0f;
        return 1;
    }

    scale = svg_Document_clampScale(img->svg, scale, graphics_Image_getMaxVectorSize());
    img->vectorPinScale = scale;

    if (scale == img->vectorScale)
        return 1;

    return graphics_Image_rasterizeVector(img, scale);
}

/* Rasterization is not free, so the scale is quantized to powers of two: a
 * sprite that is being tweened bigger re-rasterizes a handful of times instead
 * of on every single frame. Shrinking only kicks in once the image is drawn at
 * less than a quarter of the texture it holds. */
static void graphics_Image_updateVectorScale(graphics_Image *image, float sx, float sy) {
    if (!image->svg || image->vectorPinScale > 0.0f)
        return;

    /* love.graphics.scale() and friends are part of the size on screen too. */
    mat4x4 const *head = matrixstack_head();
    float globalX = hypotf(head->m[0][0], head->m[0][1]);
    float globalY = hypotf(head->m[1][0], head->m[1][1]);

    float needX = fabsf(sx) * globalX;
    float needY = fabsf(sy) * globalY;
    float need = needX > needY ? needX : needY;

    if (!(need > 0.0f) || !(need < 1.0e6f))
        return;

    if (need <= image->vectorScale && need > image->vectorScale * 0.25f)
        return;

    float target = powf(2.0f, ceilf(log2f(need)));
    target = svg_Document_clampScale(image->svg, target, graphics_Image_getMaxVectorSize());

    if (target == image->vectorScale)
        return;

    if (!graphics_Image_rasterizeVector(image, target)) {
        /* Do not retry every frame: keep what is on the GPU and let the game
         * take over explicitly with graphics_Image_setVectorScale(). */
        image->vectorPinScale = image->vectorScale;
    }
}

static const graphics_Wrap defaultWrap = {
    .verMode = graphics_WrapMode_clamp,
    .horMode = graphics_WrapMode_clamp
};

static const graphics_Filter defaultFilter = {
    .maxAnisotropy = 1.0f,
    .mipmapLodBias = 1.0f,
    .minMode = graphics_FilterMode_linear,
    .magMode = graphics_FilterMode_linear,
    .mipmapMode = graphics_FilterMode_none
};

bool graphics_Image_new_with_ImageData(graphics_Image *dst, image_ImageData *data) {
    dst->ref = calloc(1, sizeof(graphics_TextureRef));
    if (dst->ref) {
        dst->ref->holders = 1; /* the image's own */
    }
    dst->texture = NULL;
    dst->gfx = NULL;
    dst->format = -1;
    dst->filter = graphics_Texture_newFilter;
    dst->wrap = defaultWrap;
    dst->texID = 0;
    dst->path = NULL;
    dst->width = 0;
    dst->height = 0;
    dst->texWidth = 0;
    dst->texHeight = 0;
    dst->svg = NULL;
    dst->vectorScale = 1.0f;
    dst->vectorPinScale = 0.0f;

    return graphics_Image_refresh(dst, data);
}

bool graphics_Image_refresh(graphics_Image *img, image_ImageData *data) {
    /* Vector art hands its drawing over to the image, which from here on owns
     * it and re-rasterizes it while drawing. Refreshing with plain pixels drops
     * the drawing again - the image is raster art from that point on. */
    if (img->svg) {
        svg_Document_free(img->svg);
        img->svg = NULL;
        img->vectorPinScale = 0.0f;
    }
    if (image_ImageData_isVector(data)) {
        img->vectorScale = image_ImageData_getVectorScale(data);
        img->svg = image_ImageData_releaseVector(data);
    }

    /* Level 0, then master's setFilter(defaultFilter) and setWrap(defaultWrap):
     * a refresh starts the image over at linear filters and clamped edges.
     * setFilter() clamps the wrap itself, which is defaultWrap. */
    bool made = false;
    bool uploaded = graphics_Image_upload(img, data->w, data->h, image_ImageData_getChannels(data),
                                          data->surface, &made);
    (void)made;

    if (uploaded) { /* else the texture it had stays, with its size */
        img->texWidth = data->w;
        img->texHeight = data->h;
    }
    img->width = data->w;
    img->height = data->h;
    img->path = data->path;

    if (img->svg) {
        /* The pixels are just the current rasterization of the drawing; the
         * game keeps addressing the image at the size it was authored at. */
        img->width = (int) lroundf(svg_Document_getWidth(img->svg));
        img->height = (int) lroundf(svg_Document_getHeight(img->svg));
    }

    graphics_Texture_setFilter(img->texture, &defaultFilter, &img->filter, &img->wrap);
    graphics_checkGLError("image upload");
    return uploaded;
}

void graphics_Image_free(graphics_Image *obj) {
    if (obj->svg) {
        svg_Document_free(obj->svg);
        obj->svg = NULL;
    }
    graphics_Image_freeTexture(obj);
    graphics_TextureRef_release(obj->ref);
    obj->ref = NULL;
}

void graphics_Image_setFilter(graphics_Image *img, graphics_Filter const *filter) {
    graphics_Texture_setFilter(img->texture, filter, &img->filter, &img->wrap);
}

void graphics_Image_getFilter(graphics_Image *img, graphics_Filter *filter) {
    *filter = img->filter;
}

void graphics_Image_setWrap(graphics_Image *img, graphics_Wrap const *wrap) {
    img->wrap = *wrap;
    graphics_Texture_setWrap(img->texture, &img->filter, &img->wrap);
}

void graphics_Image_getWrap(graphics_Image *img, graphics_Wrap *wrap) { *wrap = img->wrap; }

void graphics_Image_draw(graphics_Image *image, graphics_Quad const *quadRect, float x, float y,
                         float r, float sx, float sy, float ox, float oy, float kx, float ky) {
    graphics_Image_updateVectorScale(image, sx, sy);

    if (quad.vao == 0) {
        return; /* the graphics have not started, or the quad could not be made */
    }
    glBindVertexArray(quad.vao);
    glBindBuffer(GL_ARRAY_BUFFER, quad.vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, quad.ibo);

    /* The unit quad was uploaded once, when the image (or canvas) was made,
     * and nothing writes to it since. Re-uploading it on every draw, as this
     * used to, reallocated the buffer once per sprite. */

    m4x4_newTransform2d(&image->tr2d, x, y, r, sx, sy, ox, oy, kx, ky);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, image->texID);

    graphics_drawArray(quadRect, &image->tr2d, quad.ibo, (GLuint)sizeof(imageIndices),
                       GL_TRIANGLE_STRIP, GL_UNSIGNED_BYTE, graphics_getColor(),
                       image->width * quadRect->w, image->height * quadRect->h);
    glBindVertexArray(0);
}
